#include "Desktop.h"

#include <algorithm>
#include <utility>

#include "widgets/Art.h"
#include "widgets/Look.h"
#include "widgets/GrabPad.h"
#include "widgets/PointerPad.h"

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

ShelfFrame frameOf(const DockView& v) {
  return shelfFrame(Shelf{}, v.screen.y);
}

Plane shelfPlane(const DockView& v) {
  return {
    {v.layout.left + v.layout.width / 2, frameOf(v).middle},
    Shelf{}.depth,
  };
}

// The shelf, laid down about its middle line: the near edge comes
// toward the viewer and is the widest.
TransformTag shelfTilt(Vec2 translate, Vec2 anchor, Vec2 scale) {
  const Shelf s;
  return transform({
    .translate = translate,
    .scale = scale,
    .tilt = {s.tilt, 0},
    .perspective = s.perspective,
    .anchor = anchor,
  });
}

// The window, mirrored on the shelf (K89): a copy, flipped and
// squashed onto the shelf's plane in front of the icons, tilted with
// it, fading toward the near edge, and inert.
Block windowMirror(const DockView& v) {
  const Mirror m = mirrorOnto(
    v.windowSize,
    v.windowCenterX,
    shelfPlane(v),
    0.5f - Shelf{}.stand,
    0.45f
  );
  return column(
    shelfTilt(m.translate, m.anchor, {1, -m.squash}),
    fade({
      .edge = FadeEdge::Bottom,
      .length = 0,
      .fromAlpha = 0.35f,
      .toAlpha = 0,
    }),
    inert(),
    v.window
  );
}

Block icon(const DockView& v, std::size_t i, float top) {
  const DockSlot& s = v.layout.slots[i];
  const DockIconView& d = v.icons[i];
  const float baseline = dockBaseline(v.screen);
  return column(
    translate(s.x, baseline - s.size - top),
    tap(
      reflected({
        .content = art(DockIcon{.art = d.app.art, .size = s.size}),
        .length = frameOf(v).front - baseline,
        .alpha = 0.55f,
      }),
      [launch = v.launch, i] { launch(i); },
      semantic(d.app.name),
      a11y({.value = d.running ? "running" : ""})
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

Block menuBar(float width) {
  return stack(
    art(MenuBarPlate{.width = width}),
    row(
      center(),
      gap(20),
      pad(12, 4),
      art(GelDot{.size = 12, .color = Look::kGelBlue}),
      lines("Notes"),
      lines("File"),
      lines("Edit"),
      lines("Format"),
      lines("Window"),
      lines("Help")
    ),
    column(translate(width - 84, 4), lines("Mon 9:41"))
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
    column(
      translate(kGripLeft, 0),
      grabPad({
        .width = kNotesSize.x - kGripLeft,
        .height = Look::kTitleBarH,
        .grab = v.grab,
        .travel = v.drag,
      })
    ),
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
  const Plane p = shelfPlane(v);
  return column(
    shelfTilt(
      {v.layout.left, p.center.y - p.depth / 2}, {0.5f, 0.5f}, {1, 1}
    ),
    art(ShelfPlate{.width = v.layout.width, .depth = p.depth})
  );
}

Block dock(const DockView& v) {
  const float baseline = dockBaseline(v.screen);
  const float top = baseline - DockMetrics{}.peak - 16;
  std::vector<Block> icons;
  for (std::size_t i = 0; i < v.icons.size(); ++i)
    icons.push_back(icon(v, i, top));
  Stack lights;
  for (std::size_t i = 0; i < v.icons.size(); ++i)
    if (v.icons[i].running)
      lights.children.push_back(runningLight(v, i));
  Stack iconRow;
  iconRow.children = std::move(icons);
  return stack(
    dockShelf(v),
    windowMirror(v),
    std::move(lights),
    column(
      translate(0, top),
      pointerPad(
        {
          .width = v.screen.x,
          .height = baseline - top,
          .pointer = v.pointer,
          .release =
            [layout = v.layout, launch = v.launch](float x) {
              if (const auto i = slotAt(layout, x)) launch(*i);
            },
        },
        // The pad spans the screen from its left edge, so its own x is
        // the screen's.
        hover([pointer = v.pointer](std::optional<Vec2> at) {
          pointer = at ? std::optional<float>(at->x) : std::nullopt;
        }),
        std::move(iconRow)
      )
    )
  );
}

Block desktop(const DesktopView& v) {
  Block window = notesWindow(v.notes);
  DockView d = v.dock;
  d.window = window;
  d.windowSize = kNotesSize;
  d.windowCenterX = v.windowAt.x + kNotesSize.x / 2;
  return themed(
    inkOnLight(Look::kInk),
    focusRing(Look::kFocusRing),
    stack(
      art(Wallpaper{.photo = v.wallpaper}),
      column(
        shadow({.sigma = 18, .offsetY = 12, .color = 0x00000080u}),
        translate(v.windowAt.x, v.windowAt.y),
        std::move(window)
      ),
      dock(d),
      menuBar(v.screen.x),
      buttonsCorner(v.windowButtons)
    )
  );
}

}  // namespace glim::classic
