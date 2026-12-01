#include <glim/toolkit/host/Host.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <unordered_map>
#include <utility>

#if !GLIM_SOFTWARE
#include <glim/shell/Surface.h>
#endif
#include <glim/paint/Renderer.h>
#include <glim/shell/Application.h>
#include <glim/shell/RunLoop.h>
#include <glim/toolkit/host/A11y.h>
#include <glim/toolkit/host/Chrome.h>
#include <glim/toolkit/host/Drive.h>
#include <glim/toolkit/host/EditMenu.h>
#include <glim/toolkit/host/FrameClock.h>
#include <glim/toolkit/host/Paint.h>
#include <glim/toolkit/host/Present.h>
#include <glim/toolkit/host/Seats.h>
#include <glim/toolkit/host/Startup.h>
#include <glim/toolkit/host/Telemetry.h>
#include <glim/toolkit/host/TextInput.h>

namespace glim {
namespace toolkit {
namespace host {

std::optional<Key> mapKey(shell::Key key) {
  switch (key) {
    case shell::Key::DpadLeft:
      return Key::Left;
    case shell::Key::DpadRight:
      return Key::Right;
    case shell::Key::DpadUp:
      return Key::Up;
    case shell::Key::DpadDown:
      return Key::Down;
    case shell::Key::Enter:
    case shell::Key::DpadCenter:
      return Key::Activate;
    default:
      return std::nullopt;
  }
}

void HoverQueue::move(Vec2 at) {
  pending_ = true;
  at_ = at;
}

void HoverQueue::leave() {
  pending_ = true;
  at_.reset();
}

bool HoverQueue::flush(
  Screen& screen, const std::function<std::pair<Block, Box>()>& build, const Engine& engine
) {
  if (!pending_) return false;
  pending_ = false;
  if (!at_) return screen.pointerLeave(engine);
  auto [tree, box] = build();
  return screen.pointerMove(tree, box, at_->x, at_->y, false, 0, engine);
}

int run(
  const Config& config,
  Screen& screen,
  Store& store,
  const Engine& engine,
  Build build,
  Record record,
  SeatViewFactory makeSeatView,
  A11ySink a11ySink,
  TelemetryHub* telemetry,
  TelemetrySink telemetrySink
) {
  if (!config.crashReport.empty()) {
    if (auto previous = takeCrashReport(config.crashReport); previous && config.crashSink) {
      config.crashSink(*previous);
    }
    installCrashHandler(config.crashReport);
  }
  std::unique_ptr<StartupReport> startup;
  if (config.startup != StartupUntil::Off) {
    startup = std::make_unique<StartupReport>();
    startup->mark("launch");
  }
  bool firstPainted = false;
  const auto presentedAt = std::make_shared<std::atomic<double>>(0.0);
  const auto startupMark = [&](const char* phase) {
    if (startup && !firstPainted) {
      startup->mark(phase);
      std::cerr << "startup reached " << phase << std::endl;
    }
  };
  SeatViewFactory effective = makeSeatView != nullptr ? makeSeatView : &makeDefaultSeatView;
  LayerFeed feed;
  if (!record) {
    record = [&](Frame& frame, const Block& tree, const Box& box) {
      if (config.prepare) config.prepare(frame.context, store);
      Engine e = measureEngine();
      e.store = store;
      paintScreen(
        frame.context,
        tree,
        box,
        e,
        feed,
        screen.focus,
        screen.focusVisible,
        screen.caretOn(store.prefs().has(A11yPref::ReduceMotion))
      );
    };
  }
  std::unique_ptr<DriveRun> drive;
  if (!config.drive.empty()) {
    drive = DriveRun::load(config.drive.c_str());
    if (!drive) {
      return 2;
    }
    // Tap paints through the telemetry seam; the app's sink still fires.
    telemetrySink = [d = drive.get(), app = std::move(telemetrySink)](const FrameTelemetry& t) {
      d->paint(t);
      if (app) {
        app(t);
      }
    };
  }
  shell::Application host;
  startupMark("application");
  shell::Window window;
  startupMark("window-new");
  window.setTitle(config.title ? config.title : "Glim");
  window.setSize(config.width, config.height);
  if (config.customTitlebar) {
    window.setCustomTitlebar(true);
  }
  if (!config.windowButtons) {
    window.setWindowButtonsVisible(false);
  }
  window.center();
  startupMark("window");

#if !GLIM_SOFTWARE
  shell::Surface surface;
  surface.attach(window);
  surface.setVSync(true);

  auto created = gpu::Device::create(surface.deviceCreateInfo());
  if (!created.ok()) {
    return 1;
  }
  gpu::Device device = std::move(created.value());
  startupMark("device");
  paint::Renderer renderer(device);
  startupMark("renderer");
#endif
  paint::Context context;
#if GLIM_SOFTWARE
  std::unique_ptr<paint::Renderer> renderer;
#endif
  const auto start = std::chrono::steady_clock::now();
  auto lastTick = start;
  bool reduceTransparency = false;
  float lastFrameMs = 0.f;
  FramePacer pacer;

  std::unordered_map<std::uint32_t, glim::Rect> attached;
  // States owned by the host loop; the window owns its size.
  Vec2 paintedSize{0.0f, 0.0f};
#if !GLIM_SOFTWARE
  // Last drawable size pushed to the GPU device. setDrawableSize
  // reallocates swapchain resources, so only push on actual change —
  // pushing every painted frame stalls nextDrawable (~1s hitches).
  int lastDrawableW = -1;
  int lastDrawableH = -1;
#endif
  // Build engine: measuring env plus this run's Store, so scoped state
  // allocates where it renders. No retained tree cache — the compositor
  // owns idle-skip, so trees rebuild per event/paint.
  const Presenter presenter = windowPresenter(window, [&screen] { screen.dirty.invalidate(); });
  const Env presentEnv{&presenter, &typeid(Presenter), engine.env};
  const WindowChrome chrome = windowChrome(window);
  const Env chromeEnv{&chrome, &typeid(WindowChrome), presentEnv};
  // Glim's edit menu: actions fixed at open; its picks and the app's own
  // menus' run after the press, on their field.
  EditRouter edits;
  const EditCommands commands = edits.commands();
  const Env editEnv{&commands, &typeid(EditCommands), chromeEnv};
  Engine active = engine;
  active.env = editEnv;
  active.store = store;
  std::vector<TextAction> menuActions;
  int menuField = -1;
  const auto buildFresh = [&](const Vec2& size) {
    Block tree = withEditMenu(build(active), screen, menuActions, [&](TextAction a) {
      edits.pick(a, menuField);
    });
    Box box = active.place(tree, {0, size.x, 0, size.y});
    return std::pair<Block, Box>(std::move(tree), box);
  };

  const auto frameAt = [&](float t) {
    return Frame{
      context,
      window,
      window.size(),
      window.safeArea(),
      reduceTransparency,
      t,
#if !GLIM_SOFTWARE
      device,
#endif
    };
  };

  // Motion follows the display (FrameClock); frameMs, the loop's own
  // interval, the wall clock.
  FrameClock motion(start);
  const auto tickClock = [&](std::chrono::steady_clock::time_point due) {
    const auto now = std::chrono::steady_clock::now();
    lastFrameMs = std::chrono::duration<float, std::milli>(now - lastTick).count();
    lastTick = now;
    screen.clock.advance(motion.tick(due, now));
    return motion.at();
  };

  // Built only once the OS asked (see Window::a11yActive); kept so a
  // screen-reader activation can tap the node it names.
  std::optional<std::vector<A11yNode>> a11yPublished;
  bool textInputActive = false;
  bool caretShown = true;
  window.setA11yPerform([&](int index, shell::A11yCommand command) {
    if (!a11yPublished || index < 0 || index >= static_cast<int>(a11yPublished->size())) return;
    const auto build = [&] { return buildFresh(window.size()); };
    if (performA11y(
          screen, (*a11yPublished)[static_cast<std::size_t>(index)], command, build, active
        ))
      screen.dirty.invalidate();
  });

  // Single choke point for every layer: shell frameMs in, toolkit
  // build/record around user paint, paint/gpu stats after draw, one
  // snapshot fanned out to pull (hub) and push (sink).
  const auto paintBody = [&](const std::chrono::steady_clock::time_point& now, float frameMs) {
    startupMark("first-event");
    const trace::Span frameSpan("frame");
    const Vec2 size = window.size();
    const bool wantTm = (telemetry != nullptr) || static_cast<bool>(telemetrySink);
    const auto b0 =
      wantTm ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    auto [tree, box] = [&] {
      const trace::Span span("build");
      return buildFresh(size);
    }();
    startupMark("build");
    const std::uint64_t built = store.revision();
    const auto b1 =
      wantTm ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    const bool a11yBridge = window.a11yActive();
    if (a11ySink || a11yBridge) {
      std::vector<A11yNode> nodes = a11yNodes(tree, box, active);
      if (a11ySink) a11ySink(nodes, screen.focus);
      if (a11yBridge) {
        window.setA11y(shellA11y(nodes, screen.focus));
        a11yPublished = std::move(nodes);
      }
    }
    // Owned text (N8): the shell's text input client follows focus.
    edits.noteFocus(screen, tree, box, active);
    if (screen.focus >= 0 || textInputActive) {
      shell::TextInputState text = shellTextInput(screen.textFocus(tree, box, active));
      textInputActive = text.active;
      window.setTextInput(std::move(text));
    }
    context.setSize(size);
    context.beginFrame();
    Frame frame = frameAt(std::chrono::duration<float>(now - start).count());
    const auto r0 =
      wantTm ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    if (record) {
      const trace::Span span("record");
      record(frame, tree, box);
    }
    startupMark("record");
    const auto r1 =
      wantTm ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    {
      const trace::Span span("finish");
      context.finish();
    }
    // Zero-cost when no native seats: sawSlots bit avoids collectSlots walk.
    if (!attached.empty() || context.sawSlots()) {
      const trace::Span span("embeds");
      syncSeats(window, context.scene(), attached, effective);
    }
    bool shown = true;
#if GLIM_SOFTWARE
    const Vec2 drawable = window.drawableSize();
    const int w = std::max(1, static_cast<int>(std::lround(drawable.x)));
    const int h = std::max(1, static_cast<int>(std::lround(drawable.y)));
    std::uint8_t* pixels = window.mapSoftware(w, h);
    if (!renderer) {
      renderer = std::make_unique<paint::Renderer>(pixels, w, h);
    } else {
      renderer->setTarget(pixels, w, h);
    }
    {
      const trace::Span span("draw");
      shown = renderer->draw(context.scene());
    }
    window.presentSoftware();
    if (startup && !firstPainted) *presentedAt = processUptimeMs();
#else
    const Vec2 drawable = window.drawableSize();
    // Round, never truncate: a truncating cast would shrink the integral
    // layer size by up to a pixel mid-flight and desync the viewport.
    // Guard: setDrawableSize reallocates, pushing every frame stalls nextDrawable.
    const int dw = static_cast<int>(std::lround(drawable.x));
    const int dh = static_cast<int>(std::lround(drawable.y));
    if (dw != lastDrawableW || dh != lastDrawableH) {
      device.setDrawableSize(dw, dh);
      lastDrawableW = dw;
      lastDrawableH = dh;
    }
    if ((startup && !firstPainted) || drive) {
      device.notifyNextPresented([presentedAt,
                                  first = startup && !firstPainted,
                                  sink = drive ? drive->presentSink()
                                               : DriveRun::PresentSink{}](gpu::PresentTiming t) {
        if (first) *presentedAt = processUptimeMs();
        if (sink) sink(t.gpuEnd, t.presented);
      });
    }
    {
      const trace::Span span("draw");
      shown = renderer.draw(context.scene());
    }
    // Nothing was submitted, so the present callback waits for the next
    // frame, which registers its own.
    if (!shown) device.notifyNextPresented({});
#endif
    if (trace::enabled()) {
#if GLIM_SOFTWARE
      if (renderer) traceStats(renderer->stats());
#else
      traceStats(renderer.stats());
#endif
    }
    if (shown && (telemetry != nullptr || telemetrySink)) {
      paint::Stats stats{};
#if GLIM_SOFTWARE
      if (renderer) {
        stats = renderer->stats();
      }
#else
      stats = renderer.stats();
#endif
      FrameTelemetry sample;
      sample.frameMs = frameMs;
      sample.buildMs = std::chrono::duration<float>(b1 - b0).count() * 1000.0f;
      sample.recordMs = std::chrono::duration<float>(r1 - r0).count() * 1000.0f;
      sample.encodeMs = stats.encodeMs;
      sample.stats = stats;
      sample.size = size;
      sample.safeArea = window.safeArea();
      sample.time = std::chrono::duration<float>(now - start).count();
      sample.revision = store.revision();
      if (telemetry != nullptr) {
        telemetry->push(sample);
      }
      if (telemetrySink) {
        telemetrySink(sample);
      }
    }
    startupMark("encode");
    firstPainted = firstPainted || shown;
    settlePaint(screen, built, shown);
  };

  // Input never paints inline: a burst of events between two vsyncs
  // coalesces into the next Frame's one paint, so queued input is not
  // stuck behind a GPU-bound paint per event.
  const auto invalidate = [&] { screen.dirty.invalidate(); };
  HoverQueue hovers;
  // Reported at close: on iOS the run loop never returns to the caller.
  std::optional<bool> driveOk;
  const auto reportDrive = [&] {
    if (!drive || driveOk) return;
    driveOk = drive->finish(config.driveTrace.empty() ? nullptr : config.driveTrace.c_str());
    std::cout << std::flush;
  };

  window.setTextInputCallback([&](const shell::TextInputChange& change) {
    auto [tree, box] = buildFresh(window.size());
    if (applyTextInput(screen, tree, box, change, active)) invalidate();
  });
  window.setEventCallback([&](const shell::Event& e) {
    using T = shell::EventType;
    if (e.type() == T::WindowClosed) {
      reportDrive();
      shell::RunLoop().stop();
      return;
    }
    if (e.type() == T::KeyDown && e.key() == shell::Key::Escape) {
      reduceTransparency = !reduceTransparency;
      invalidate();
      return;
    }
    if (e.type() == T::PointerDown && e.button() == shell::PointerButton::Right) {
      auto [tree, box] = buildFresh(window.size());
      if (screen.contextPress(tree, box, e.x(), e.y(), active)) {
        menuActions = editMenuActions(screen, tree, box, active);
        menuField = screen.focus;
      }
      invalidate();
      return;
    }
    if (e.type() == T::PointerDown) {
      auto [tree, box] = buildFresh(window.size());
      if (screen.pointerDown(tree, box, e.x(), e.y(), e.pointerId(), active, e.shift())) {
        edits.runPending(screen, [&] { return buildFresh(window.size()); }, active);
        invalidate();
      } else if (config.customTitlebar && e.y() < config.titleDragHeight) {
        // Empty chrome drags: toolkit ignored the press inside the
        // custom header strip, so hand it to AppKit. Controls that
        // consumed the press (buttons, sliders, nav) never reach here.
        window.dragWindow();
      }
      return;
    }
    if (e.type() == T::PointerUp) {
      auto [tree, box] = buildFresh(window.size());
      if (screen.pointerUp(tree, box, e.x(), e.y(), active)) {
        invalidate();
      }
      return;
    }
    if (e.type() == T::PointerMove) {
      if (e.button() == shell::PointerButton::None) {
        hovers.move({e.x(), e.y()});
        return;
      }
      auto [tree, box] = buildFresh(window.size());
      if (screen.pointerMove(tree, box, e.x(), e.y(), true, e.pointerId(), active)) {
        invalidate();
      }
      return;
    }
    if (e.type() == T::PointerLeave) {
      hovers.leave();
      return;
    }
    if (e.type() == T::Wheel) {
      tickClock({});
      auto [tree, box] = buildFresh(window.size());
      if (screen.wheel(tree, box, e.x(), e.y(), e.dx(), e.dy(), active)) {
        invalidate();
      }
      return;
    }
    if (e.type() == T::KeyDown) {
      if (auto key = mapKey(e.key())) {
        auto [tree, box] = buildFresh(window.size());
        if (screen.key(tree, box, *key, active)) {
          invalidate();
        }
      }
      return;
    }
    if (e.type() == T::WindowResized) {
      const Vec2 size = window.size();
      if (size.x == paintedSize.x && size.y == paintedSize.y) {
        return;
      }
      // Paint synchronously inside the tracking iteration so paint, geometry,
      // and seat frames land in the same commit. Tick paints must not repaint
      // here or the two sources interleave phases and judder.
      paintBody(motion.at(), 0.f);
      paintedSize = window.size();
      return;
    }
    if (e.type() == T::Frame) {
      if (!a11yPublished && window.a11yActive()) invalidate();
      if (startup && *presentedAt > 0.0) {
        startup->markAt("presented", presentedAt->exchange(-1.0));
        shell::RunLoop().stop();
        return;
      }
      if (startup && firstPainted && config.startup == StartupUntil::Encoded) {
        shell::RunLoop().stop();
        return;
      }
      const double elapsed =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
      if (!pacer.admit(elapsed, targetFps(config.power))) {
        return;
      }
      // Clock ticks every admitted vsync; the scene re-records only when Screen's
      // revision moved. Live values step first (tree-free); their writes
      // bump the revision and paint below.
      const auto now = tickClock(e.frameTime());
      if (store.valuesLive()) {
        store.stepValues(screen.clock.now);
      }
      // The caret blinks only while a field holds focus; each flip repaints.
      if (textInputActive) {
        const bool on = screen.caretOn(store.prefs().has(A11yPref::ReduceMotion));
        if (on != caretShown) invalidate();
        caretShown = on;
      }
      if (screen.held) {
        auto [tree, box] = buildFresh(window.size());
        if (screen.holdTick(tree, box, active)) {
          menuActions = editMenuActions(screen, tree, box, active);
          menuField = screen.focus;
          invalidate();
        }
      }
      if (screen.moving()) {
        auto [tree, box] = buildFresh(window.size());
        screen.tick(tree, box, active);
      }
      // Hover handlers write State; the revision they move repaints.
      hovers.flush(screen, [&] { return buildFresh(window.size()); }, active);
      if (screen.needsPaint(store)) {
        paintBody(now, lastFrameMs);
        paintedSize = window.size();
      }
    }
  });
  window.show();
  startupMark("show");
  if (drive) {
    drive->start(window);
  }
  host.run();
  if (startup) {
    std::cout << startup->summary();
  }
  reportDrive();
  return driveOk.value_or(true) ? 0 : 1;
}

int run(
  const Config& config,
  Build build,
  Record record,
  SeatViewFactory makeSeatView,
  A11ySink a11ySink,
  TelemetryHub* telemetry,
  TelemetrySink telemetrySink
) {
  // Owned defaults: the loop borrows these, so locals must outlive it.
  Store store;
  Screen screen;
  Engine engine = measureEngine();
  return run(
    config, screen, store, engine, build, record, makeSeatView, a11ySink, telemetry, telemetrySink
  );
}

}  // namespace host
}  // namespace toolkit
}  // namespace glim
