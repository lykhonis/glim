#include "Classic.h"

#include <cmath>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

#include "Appearance.h"
#include "Desk.h"
#include "Desktop.h"
#include "Dock.h"
#include "Menus.h"
#include "Notes.h"
#include "glim/image/Load.h"
#include "glim/toolkit/host/Host.h"
#include "widgets/Look.h"
#include "widgets/Photo.h"

namespace glim::classic {

using namespace toolkit;

namespace {

State<bool> running(Scope app, const DockApp& a) {
  return app.state("dock/running/" + a.name, a.runningAtStart);
}

// How far the bell has grown, 0 at rest to 1 under the pointer: it
// eases in as the pointer enters the Dock and out as it leaves.
float dockReach(Scope app, bool over) {
  const float goal = over ? 1.0f : 0.0f;
  State<float> last = app.state("dock/reach/goal", goal);
  Anim<float> reach(
    app, "dock/reach", goal, {.dur = 0.18f, .ease = easeOut}
  );
  if (*last != goal) {
    last = goal;
    reach = goal;
  }
  return *reach;
}

// A launched icon bounces: phase runs 0 to 1 over the hop, and the
// height is two arches of it, the second lower.
float dockHop(Scope app, const DockApp& a) {
  Anim<float> phase(
    app, "dock/hop/" + a.name, 1.0f, {.dur = 0.9f, .ease = easeLinear}
  );
  const float t = *phase;
  if (t >= 1.0f) return 0.0f;
  constexpr float kPi = 3.14159265f;
  constexpr float kHeight = 26.0f;
  return kHeight * (1.0f - t) * std::fabs(std::sin(t * 2.0f * kPi));
}

void launchHop(Scope app, const DockApp& a) {
  Anim<float> phase(
    app, "dock/hop/" + a.name, 1.0f, {.dur = 0.9f, .ease = easeLinear}
  );
  phase.snap(0.0f);
  phase = 1.0f;
}

constexpr const char* kScreenKey = "screen";
constexpr const char* kShadowSizeKey = "appearance/shadow-size";
constexpr const char* kShadowDarknessKey = "appearance/shadow-darkness";
constexpr const char* kTranslucencyKey = "appearance/translucency";
constexpr const char* kWallpaperKey = "wallpaper";

// The picture sits next to the example (assets/wallpaper.jpg); a
// missing file leaves the wash.
Photo loadWallpaper(paint::Context& ctx) {
  std::string file = __FILE__;
  file = file.substr(0, file.find_last_of("/\\")) +
         "/../assets/wallpaper.jpg";
  image::Image im;
  if (!image::load(file.c_str(), &im) || im.empty()) return {};
  const std::uint32_t id =
    ctx.addImage(im.width, im.height, im.rgba.data());
  if (id == 0) return {};
  return {id, im.width, im.height, &ctx};
}

Engine engineFor(Store& store) {
  Engine e = host::measureEngine();
  e.store = store;
  return e;
}

}  // namespace

Appearance appearanceIn(Store& store) {
  const Appearance stock;
  return {
    .shadowSize = *store.state(kShadowSizeKey, stock.shadowSize),
    .shadowDarkness =
      *store.state(kShadowDarknessKey, stock.shadowDarkness),
    .translucency = *store.state(kTranslucencyKey, stock.translucency),
  };
}

Vec2 screenSize(Scope app) { return *app.state(kScreenKey, kScreen); }

void prepareClassic(paint::Context& ctx, Store& store) {
  State<Vec2> screen = store.state(kScreenKey, kScreen);
  const Vec2 size = ctx.size();
  if (screen->x != size.x || screen->y != size.y) screen = size;
  State<Photo> wallpaper = store.state(kWallpaperKey, Photo{});
  if (wallpaper->owner == &ctx && wallpaper->id != 0 &&
      ctx.images().get(wallpaper->id))
    return;
  wallpaper = loadWallpaper(ctx);
}

Block classicTree(
  Scope app,
  Vec2 screen,
  const host::WindowChrome& chrome,
  const host::EditCommands& edits
) {
  State<TextEdit> title = app.state("notes/title", TextEdit{});
  State<TextEdit> body = app.state("notes/body", TextEdit{});
  State<TextEdit> password = app.state("notes/password", TextEdit{});
  State<std::optional<Note>> saved =
    app.state("notes/saved", std::optional<Note>{});
  const Note now{title->text, body->text};
  State<MenuState> menus = app.state("menus", MenuState{});
  State<bool> about = app.state("about", false);
  State<float> shadowSize =
    app.state(kShadowSizeKey, Appearance{}.shadowSize);
  State<float> shadowDarkness =
    app.state(kShadowDarknessKey, Appearance{}.shadowDarkness);
  State<float> translucency =
    app.state(kTranslucencyKey, Appearance{}.translucency);
  const Appearance look{
    .shadowSize = *shadowSize,
    .shadowDarkness = *shadowDarkness,
    .translucency = *translucency,
  };
  const auto run =
    [=, close = chrome.close, pick = edits.pick](MenuCommand c) {
      menus = MenuState{};
      if (const auto a = editAction(c)) {
        if (pick) pick(*a);
        return;
      }
      switch (c) {
        case MenuCommand::About:
          about = true;
          break;
        case MenuCommand::Quit:
          if (close) close();
          break;
        case MenuCommand::NewNote:
          title = TextEdit{};
          body = TextEdit{};
          password = TextEdit{};
          saved = std::nullopt;
          break;
        case MenuCommand::Save:
          saved = now;
          break;
        default:
          break;
      }
    };
  // The edit actions are read only while a menu is open: they ask the
  // clipboard.
  const MenuAbilities can{
    .edits = menus->open && edits.available ? edits.available()
                                            : std::vector<TextAction>{},
    .quit = static_cast<bool>(chrome.close),
  };

  const std::vector<DockApp>& apps = dockApps();
  std::vector<DockIconView> icons;
  for (const DockApp& a : apps)
    icons.push_back({a, *running(app, a), dockHop(app, a)});
  State<std::optional<float>> pointer =
    app.state("dock/pointer", std::optional<float>{});
  // Where the pointer last was over the Dock: the bell eases out there.
  State<float> lastX = app.state("dock/lastX", screen.x / 2);
  if (*pointer && *lastX != **pointer) lastX = **pointer;
  const float reach = dockReach(app, pointer->has_value());

  const DeskFrame frame{
    .screen = screen,
    .top = Look::kMenuBarH,
    .grip = Look::kTitleBarH,
  };
  State<Desk> desk = app.state("desk", startDesk(kNotesSize));
  const Shelf shelf;
  DockMetrics metrics;
  metrics.peak = metrics.base + (metrics.peak - metrics.base) * reach;
  const DockLayout layout = dockLayout(
    apps.size(),
    screen.x / 2,
    reach > 0.0f ? std::optional<float>(*lastX) : std::nullopt,
    metrics
  );

  const auto titleBar = [desk, frame](WindowId id) {
    return TitleBarView{
      .drag = [desk, frame, id](Vec2 travel
              ) { desk = moveWindow(*desk, id, travel, frame); },
      .raise = [desk, id] { desk = raiseWindow(*desk, id); },
    };
  };
  // Back to front; the one in front casts the front shadow.
  const std::optional<WindowId> front = frontWindow(*desk);
  std::vector<WindowSlot> windows;
  for (const DeskWindow& w : desk->windows) {
    if (!w.open) continue;
    const Vec2 at = windowAt(w, frame);
    windows.push_back({
      .id = w.id,
      .at = at,
      .mirror = shelfReflection(
        {at, w.size}, layout, shelf, shelfFrame(shelf, screen.y)
      ),
      .shadow = shadowFor(
        w.id == front ? Elevation::FrontWindow : Elevation::BackWindow,
        look
      ),
    });
  }

  return desktop({
    .screen = screen,
    .wallpaper = *app.state(kWallpaperKey, Photo{}),
    .notes =
      {
        .title = title,
        .body = body,
        .password = password,
        .status = noteStatus(now, *saved),
        .save = [saved, now] { saved = now; },
        .titleBar = titleBar(WindowId::Notes),
      },
    .settings =
      {
        .shadowSize = shadowSize,
        .shadowDarkness = shadowDarkness,
        .translucency = translucency,
        .done =
          [desk] { desk = closeWindow(*desk, WindowId::Settings); },
        .titleBar = titleBar(WindowId::Settings),
      },
    .menuBar =
      {
        .width = screen.x,
        .menus = menuBarMenus(can, *menus),
        .state = *menus,
        .set =
          [menus](MenuState next) {
            if (next != *menus) menus = next;
          },
        .run = run,
        .shadow = shadowFor(Elevation::Menu, look),
        .look = menuLook(look),
      },
    .about =
      {
        .open = *about,
        .close = [about] { about = false; },
        .shadow = shadowFor(Elevation::Panel, look),
      },
    .windows = std::move(windows),
    .windowButtons = chrome.buttonsVisible,
    .dock =
      {
        .screen = screen,
        .layout = layout,
        .icons = std::move(icons),
        .pointer = pointer,
        .launch =
          [app, desk](std::size_t i) {
            const DockApp& a = dockApps()[i];
            running(app, a) = true;
            launchHop(app, a);
            if (const auto id = windowOfApp(a.name))
              desk = openWindow(
                *desk,
                *id,
                *id == WindowId::Settings ? kSettingsSize : kNotesSize
              );
          },
      },
  });
}

std::string classicDump(Store& store, Vec2 screen) {
  Engine e = engineFor(store);
  Block tree = classicTree(rootScope(e), screen);
  Box box = e.place(tree, {0, screen.x, 0, screen.y});
  std::ostringstream os;
  dump(os, tree, box, e);
  return os.str();
}

std::string classicA11yDump(Store& store, Vec2 screen) {
  Engine e = engineFor(store);
  Block tree = classicTree(rootScope(e), screen);
  Box box = e.place(tree, {0, screen.x, 0, screen.y});
  std::ostringstream os;
  dumpA11y(os, a11yNodes(tree, box, e));
  return os.str();
}

void paintClassicScene(
  paint::Context& ctx, host::LayerFeed& feed, Store& store
) {
  Engine e = engineFor(store);
  prepareClassic(ctx, store);
  Block tree = classicTree(rootScope(e), ctx.size());
  Box box = e.place(tree, {0, ctx.size().x, 0, ctx.size().y});
  host::paintScreen(ctx, tree, box, e, feed, -1, false);
}

}  // namespace glim::classic
