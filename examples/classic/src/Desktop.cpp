#include "Desktop.h"

#include <algorithm>
#include <utility>

#include "widgets/Anchored.h"
#include "widgets/Art.h"
#include "widgets/Look.h"

namespace glim::classic {

using namespace toolkit;

namespace {

constexpr float kFieldGap = 6.0f;
constexpr Vec2 kSaveSize{84.0f, 24.0f};
// Where the traffic lights end: the rest of the title bar drags.
constexpr float kGripLeft = 72.0f;

Block field(
  State<TextEdit> value,
  float width,
  const char* name,
  const char* placeholder,
  TextRules rules
) {
  return stack(
    art(FieldWell{.width = width, .height = FieldGeometry::height()}),
    textField(
      {
        .value = std::move(value),
        .width = width,
        .placeholder = placeholder,
        .rules = rules,
      },
      semantic(name)
    )
  );
}

ShadowTag shadowOf(const ShadowLook& s) {
  return shadow(
    {.sigma = s.sigma, .offsetY = s.offsetY, .color = s.color}
  );
}

ShelfFrame frameOf(const DockView& v) {
  return shelfFrame(Shelf{}, v.screen.y);
}

// The shelf's flat plane, laid down in place about its middle line:
// the near edge comes toward the viewer and is the widest.
TransformTag shelfLaid(const DockView& v) {
  const Shelf s;
  return transform({
    .translate = {v.layout.left, frameOf(v).middle - s.depth / 2},
    .tilt = {s.tilt, 0},
    .perspective = s.perspective,
  });
}

// The window's image in the shelf (K89): a copy in the shelf's plane,
// laid down with it, cut to it, faded from the mirror line at its back
// edge toward its front, and inert. Whatever part of the window stands
// above the line is what shows, even with the rest sunk behind the
// shelf. Flipped about its top edge, its bottom-left lands on the
// image's corner; it hangs under the plane's area, so it lifts by the
// depth.
Block windowMirror(const DockView& v, const ShelfImage& image) {
  const float depth = Shelf{}.depth;
  const ShelfReflection& r = image.at;
  return anchored(
    {
      .children =
        {
          art(Veil{.size = {v.layout.width, depth}}),
          column(
            transform({
              .translate = {r.at.x, r.at.y + image.size.y - depth},
              .scale = {1, -1},
              .anchor = {0, 0},
            }),
            image.window
          ),
        },
    },
    shelfLaid(v),
    clip(),
    fade({
      .edge = FadeEdge::Top,
      .length = depth,
      .fromAlpha = 0.35f,
      .toAlpha = 0,
    }),
    inert()
  );
}

// Icons stand on the bottom of a row as tall as the tallest, so one
// mirror of the whole row reflects every icon about the baseline: the
// row drawn again, flipped about its bottom edge, fading out toward the
// shelf's front, and inert (K89).
Block icon(const DockView& v, std::size_t i, float tallest) {
  const DockSlot& s = v.layout.slots[i];
  const DockIconView& d = v.icons[i];
  return column(
    translate(s.x, tallest - s.size - d.lift),
    tap(
      art(DockIcon{.art = d.app.art, .size = s.size}),
      [launch = v.launch, i] { launch(i); },
      semantic(d.app.name),
      a11y({.value = d.running ? "running" : ""})
    )
  );
}

Block iconRow(const DockView& v, float top) {
  float tallest = 0;
  for (const DockSlot& s : v.layout.slots)
    tallest = std::max(tallest, s.size);
  Stack icons;
  for (std::size_t i = 0; i < v.icons.size(); ++i)
    icons.children.push_back(icon(v, i, tallest));
  const float baseline = dockBaseline(v.screen);
  Stack mirror = icons;
  return column(
    translate(0, baseline - tallest - top),
    stack(
      std::move(icons),
      column(
        transform({.scale = {1, -1}, .anchor = {0.5f, 1}}),
        fade({
          .edge = FadeEdge::Bottom,
          .length = frameOf(v).front - baseline,
          .fromAlpha = 0.55f,
          .toAlpha = 0,
        }),
        inert(),
        std::move(mirror)
      )
    )
  );
}

Block runningLight(const DockView& v, std::size_t i) {
  const DockSlot& s = v.layout.slots[i];
  const ShelfFrame f = frameOf(v);
  return column(
    inert(),
    translate(
      s.x + (s.size - RunningLight::kWidth) / 2,
      f.baseline + (f.front - f.baseline) * 0.55f -
        RunningLight::kHeight / 2
    ),
    art(RunningLight{})
  );
}

}  // namespace

namespace {

float menuHeight(const Menu& menu) {
  return static_cast<float>(menu.items.size()) * Look::kMenuRowH + 8;
}

Block dropMenu(const MenuBarView& v, const Menu& menu) {
  Column rows;
  for (std::size_t i = 0; i < menu.items.size(); ++i) {
    const MenuItem& item = menu.items[i];
    Block row = art(MenuRow{
      .label = item.label,
      .width = Look::kMenuW,
      .enabled = item.enabled,
      .lit = item.lit,
    });
    if (item.enabled)
      row = tap(
        std::move(row),
        [run = v.run, command = item.command] { run(command); },
        semantic("menu/" + menu.title + "/" + item.label),
        hover([set = v.set, state = v.state, i](std::optional<Vec2> at
              ) { set(hoverItem(state, i, at.has_value())); })
      );
    rows.children.push_back(std::move(row));
  }
  return stack(
    art(MenuPanel{
      .width = Look::kMenuW,
      .height = menuHeight(menu),
      .alpha = v.look.panelAlpha,
    }),
    finish(std::move(rows), translate(0, 4))
  );
}

// The titles' rooms without their paint, offset like the titles by room
// rather than a transform (which would end a frost run); the open title
// hangs `hang`.
Block titleRooms(const MenuBarView& v, Block hang) {
  Row rooms;
  rooms.children.push_back(art(Blank{.width = kButtonsCorner.x}));
  for (std::size_t i = 0; i < v.menus.size(); ++i) {
    Block room = art(MenuTitleRoom{.label = v.menus[i].title});
    if (v.state.open == i)
      room = anchored({.children = {std::move(room), std::move(hang)}});
    rooms.children.push_back(std::move(room));
  }
  return Block(std::move(rooms));
}

Block menuTitle(const MenuBarView& v, std::size_t i) {
  const Menu& menu = v.menus[i];
  const bool open = v.state.open == i;
  Block title = tap(
    art(MenuTitle{.label = menu.title, .open = open}),
    [set = v.set, state = v.state, i] { set(pressTitle(state, i)); },
    semantic("menu/" + menu.title),
    hover([set = v.set, state = v.state, i](std::optional<Vec2> at) {
      if (at) set(hoverTitle(state, i));
    })
  );
  if (!open) return title;
  return anchored({.children = {std::move(title), dropMenu(v, menu)}});
}

}  // namespace

Block menuBar(const MenuBarView& v, Vec2 screen) {
  // Titles start past the corner the window's buttons show in.
  Row titles;
  for (std::size_t i = 0; i < v.menus.size(); ++i)
    titles.children.push_back(menuTitle(v, i));
  // Frost first, as one run: the bar's, then the open menu's, with the
  // menu's shadow cast before them by a sheet of its shape that is not
  // drawn itself (Leopard: frost, then a white sheet, then content).
  Stack bar;
  if (v.state.open)
    bar.children.push_back(
      tap(art(Veil{.size = screen}), [set = v.set] { set({}); })
    );
  const Menu* open = v.state.open ? &v.menus[*v.state.open] : nullptr;
  if (open) {
    ShadowTag cast = shadowOf(v.shadow);
    cast.opacity = 0;
    bar.children.push_back(titleRooms(
      v,
      column(
        cast,
        art(
          MenuPanel{.width = Look::kMenuW, .height = menuHeight(*open)}
        )
      )
    ));
  }
  bar.children.push_back(column(
    backdrop({.blur = v.look.frost}),
    art(Veil{.size = {v.width, Look::kMenuBarH}})
  ));
  if (open)
    bar.children.push_back(titleRooms(
      v,
      column(
        backdrop({.blur = v.look.frost, .radius = 5}),
        art(Veil{.size = {Look::kMenuW, menuHeight(*open)}})
      )
    ));
  bar.children.push_back(
    art(MenuBarPlate{.width = v.width, .alpha = v.look.barAlpha})
  );
  bar.children.push_back(column(
    translate(12, (Look::kMenuBarH - 12) / 2),
    art(GelDot{.size = 12, .color = Look::kGelBlue})
  ));
  bar.children.push_back(
    column(translate(v.width - 84, 4), lines("Mon 9:41"))
  );
  bar.children.push_back(
    column(translate(kButtonsCorner.x, 0), std::move(titles))
  );
  // Cancel closes the open menu; a pressed title holds focus, so it
  // reaches the bar.
  return finish(
    std::move(bar),
    onKey([set = v.set,
           open = v.state.open.has_value()](const KeyPress& k) {
      if (k.key != Key::Cancel || !open) return KeyResult::Pass;
      set({});
      return KeyResult::Consumed;
    })
  );
}

Block aboutPanel(const AboutView& v, Vec2 screen) {
  constexpr Vec2 kSize{280.0f, 150.0f};
  constexpr Vec2 kOk{72.0f, 24.0f};
  return column(
    shadowOf(v.shadow),
    translate((screen.x - kSize.x) / 2, (screen.y - kSize.y) / 3),
    stack(
      art(WindowFrame{
        .width = kSize.x,
        .height = kSize.y,
        .title = "About Classic",
      }),
      column(
        gap(4),
        pad(20, 0),
        translate(0, Look::kTitleBarH + 18),
        lines("Classic"),
        lines("A late-2000s desktop, drawn by Glim.")
      ),
      column(
        translate(kSize.x - 20 - kOk.x, kSize.y - 16 - kOk.y),
        tap(
          art(GelPill{.width = kOk.x, .height = kOk.y, .label = "OK"}),
          v.close,
          semantic("OK")
        )
      )
    )
  );
}

Block buttonsCorner(std::function<void(bool visible)> show) {
  // An empty column padded to the corner's size.
  return column(
    pad(
      static_cast<int>(kButtonsCorner.x / 2),
      static_cast<int>(kButtonsCorner.y / 2)
    ),
    hover([show = std::move(show)](std::optional<Vec2> at) {
      if (show) show(at.has_value());
    })
  );
}

namespace {

// The part of a title bar past the traffic lights: a drag moves the
// window by the travel from the press, which keeps the grab point under
// the pointer, and the release raises it.
Block titleBar(const TitleBarView& v, float width) {
  return column(
    translate(kGripLeft, 0),
    drag(
      art(Blank{.width = width - kGripLeft, .height = Look::kTitleBarH}
      ),
      [v](const Drag& d) {
        if (d.phase == Drag::Phase::Move && v.drag)
          v.drag({d.at.x - d.down.x, d.at.y - d.down.y});
        if (d.phase == Drag::Phase::Up && v.raise) v.raise();
      }
    )
  );
}

Block labelled(const char* name, State<float> value) {
  return column(
    gap(4),
    lines(name),
    slider(
      {
        .value = std::move(value),
        .lo = 0,
        .hi = 1,
        .step = 0.25f,
        .width = 260,
      },
      semantic(name)
    )
  );
}

}  // namespace

Block settingsWindow(const SettingsView& v) {
  constexpr Vec2 kDone{72.0f, 24.0f};
  return stack(
    art(WindowFrame{
      .width = kSettingsSize.x,
      .height = kSettingsSize.y,
      .title = "Settings",
    }),
    column(
      gap(12),
      pad(20, 16),
      translate(0, Look::kTitleBarH),
      labelled("Shadow size", v.shadowSize),
      labelled("Shadow darkness", v.shadowDarkness),
      labelled("Menu translucency", v.translucency)
    ),
    titleBar(v.titleBar, kSettingsSize.x),
    column(
      translate(
        kSettingsSize.x - 20 - kDone.x, kSettingsSize.y - 16 - kDone.y
      ),
      tap(
        art(
          GelPill{.width = kDone.x, .height = kDone.y, .label = "Done"}
        ),
        v.done,
        semantic("Done")
      )
    )
  );
}

Block notesWindow(const NotesView& v) {
  const float inner = kNotesSize.x - 40;
  return stack(
    art(WindowFrame{
      .width = kNotesSize.x,
      .height = kNotesSize.y,
      .title = "Notes",
    }),
    column(
      gap(static_cast<int>(kFieldGap)),
      pad(20, 16),
      translate(0, Look::kTitleBarH),
      lines("Title"),
      field(v.title, inner, "Title", "Untitled", {}),
      lines("Body"),
      field(v.body, inner, "Body", "Write something", {}),
      lines("Password"),
      field(v.password, 200, "Password", "Required", {.secure = true})
    ),
    column(translate(20, kNotesSize.y - 34), lines(v.status)),
    titleBar(v.titleBar, kNotesSize.x),
    column(
      translate(
        kNotesSize.x - 20 - kSaveSize.x, kNotesSize.y - 20 - kSaveSize.y
      ),
      tap(
        art(GelPill{
          .width = kSaveSize.x,
          .height = kSaveSize.y,
          .label = "Save",
        }),
        v.save,
        semantic("Save")
      )
    )
  );
}

float dockBaseline(Vec2 screen) {
  return shelfFrame(Shelf{}, screen.y).baseline;
}

Block dockShelf(const DockView& v) {
  return column(
    shelfLaid(v),
    art(ShelfPlate{.width = v.layout.width, .depth = Shelf{}.depth})
  );
}

Block dock(const DockView& v) {
  const float baseline = dockBaseline(v.screen);
  const float top = baseline - DockMetrics{}.peak - 16;
  Stack lights;
  for (std::size_t i = 0; i < v.icons.size(); ++i)
    if (v.icons[i].running)
      lights.children.push_back(runningLight(v, i));
  Stack mirrors;
  for (const ShelfImage& image : v.mirrors)
    mirrors.children.push_back(windowMirror(v, image));
  return stack(
    dockShelf(v),
    std::move(mirrors),
    std::move(lights),
    column(
      translate(0, top),
      // Follows a press across the icons while it stays on the Dock,
      // and opens the icon a release on the Dock lands on. The pad
      // spans the screen from its left edge, so its own x is the
      // screen's.
      drag(
        stack(
          art(Blank{.width = v.screen.x, .height = baseline - top}),
          iconRow(v, top)
        ),
        [pointer = v.pointer,
         layout = v.layout,
         launch = v.launch](const Drag& d) {
          const bool inside =
            d.at.x >= d.box.x && d.at.x < d.box.x + d.box.w &&
            d.at.y >= d.box.y && d.at.y < d.box.y + d.box.h;
          if (d.phase == Drag::Phase::Up) {
            pointer = std::nullopt;
            if (!inside) return;
            if (const auto i = slotAt(layout, d.at.x)) launch(*i);
            return;
          }
          pointer = inside || d.phase == Drag::Phase::Down
                      ? std::optional<float>(d.at.x)
                      : std::nullopt;
        },
        hover([pointer = v.pointer](std::optional<Vec2> at) {
          pointer = at ? std::optional<float>(at->x) : std::nullopt;
        })
      )
    )
  );
}

Block desktop(const DesktopView& v) {
  Stack windows;
  DockView d = v.dock;
  for (const WindowSlot& w : v.windows) {
    const bool notes = w.id == WindowId::Notes;
    Block window =
      notes ? notesWindow(v.notes) : settingsWindow(v.settings);
    const Vec2 size = notes ? kNotesSize : kSettingsSize;
    if (w.mirror)
      d.mirrors.push_back(
        {.window = window, .size = size, .at = *w.mirror}
      );
    windows.children.push_back(column(
      shadowOf(w.shadow), translate(w.at.x, w.at.y), std::move(window)
    ));
  }
  return themed(
    inkOnLight(Look::kInk),
    focusRing(Look::kFocusRing),
    stack(
      art(Wallpaper{.photo = v.wallpaper}),
      std::move(windows),
      dock(d),
      v.about.open ? aboutPanel(v.about, v.screen) : Block(stack()),
      menuBar(v.menuBar, v.screen),
      buttonsCorner(v.windowButtons)
    )
  );
}

}  // namespace glim::classic
