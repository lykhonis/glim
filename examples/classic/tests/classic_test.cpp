#include <glim/image/Golden.h>
#include <glim/image/Image.h>
#include <glim/image/Png.h>
#include <glim/paint/Context.h>
#include <glim/paint/FramePacket.h>
#include <glim/paint/Software.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Classic.h"
#include "Desktop.h"
#include "Dock.h"
#include "Menus.h"
#include "Notes.h"
#include "Appearance.h"
#include "Desk.h"
#include "Stage.h"
#include "glim/toolkit.h"
#include "glim/toolkit/host/EditMenu.h"
#include "glim/toolkit/host/Host.h"
#include "glim/toolkit/host/Paint.h"
#include "widgets/Art.h"
#include "widgets/Look.h"

using namespace glim::toolkit;
namespace classic = glim::classic;
using glim::Vec2;

namespace {

bool has(const std::string& s, std::string_view part) {
  return s.find(part) != std::string::npos;
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

// The edit menu's clipboard, in memory.
std::string& clip() {
  static std::string text;
  return text;
}
glim::shell::ClipboardText readClip(glim::shell::ClipboardSource source
) {
  if (source != glim::shell::ClipboardSource::Clipboard) return {};
  return {
    clip().empty() ? glim::shell::ClipboardStatus::Empty
                   : glim::shell::ClipboardStatus::Ok,
    clip(),
  };
}
glim::shell::ClipboardStatus writeClip(std::string_view text) {
  clip() = std::string(text);
  return glim::shell::ClipboardStatus::Ok;
}
constexpr host::ClipboardAccess kClip{readClip, writeClip};

// The host loop's routing, headless: a fresh tree per event, the edit
// menu over it while open, and picks run after their press.
struct Desk {
  Store store;
  Screen screen;
  Engine engine = [this] {
    Engine e = host::measureEngine();
    e.store = store;
    return e;
  }();
  std::vector<TextAction> menu;
  int menuField = -1;
  host::EditRouter edits{kClip};
  host::EditCommands commands = edits.commands();
  // What the app asked of the window's own buttons, in order.
  std::vector<bool> buttons;
  bool closed = false;
  host::WindowChrome chrome{
    [this](bool visible) { buttons.push_back(visible); },
    [this] { closed = true; },
  };

  std::pair<Block, Box> frame() {
    Block tree = host::withEditMenu(
      classic::classicTree(
        rootScope(engine), classic::kScreen, chrome, commands
      ),
      screen,
      menu,
      [this](TextAction a) { edits.pick(a, menuField); }
    );
    Box box = engine.place(
      tree, {0, classic::kScreen.x, 0, classic::kScreen.y}
    );
    // As the host notes it each frame.
    edits.noteFocus(screen, tree, box, engine);
    return {std::move(tree), box};
  }
  Box boxOf(std::string_view name) {
    auto [tree, box] = frame();
    // A control by its name first, else text by what it says: the
    // edit menu's buttons are read by their labels.
    const std::vector<A11yNode> nodes = a11yNodes(tree, box, engine);
    for (const bool focusable : {true, false})
      for (const A11yNode& n : nodes)
        if (n.focusable == focusable &&
            (n.label == name || n.id == name))
          return n.box;
    std::cerr << "no a11y node " << name << "\n";
    std::ostringstream os;
    dumpA11y(os, a11yNodes(tree, box, engine));
    std::cerr << os.str();
    std::abort();
  }
  void press(float x, float y) {
    {
      auto [tree, box] = frame();
      if (screen.pointerDown(tree, box, x, y, 1, engine))
        edits.runPending(screen, [this] { return frame(); }, engine);
    }
    auto [tree, box] = frame();
    screen.pointerUp(tree, box, x, y, engine);
  }
  void tapOn(std::string_view name) {
    const Box b = boxOf(name);
    press(b.x + b.w / 2, b.y + b.h / 2);
  }
  void drag(Vec2 from, Vec2 to, int steps) {
    {
      auto [tree, box] = frame();
      screen.pointerDown(tree, box, from.x, from.y, 1, engine);
    }
    for (int i = 1; i <= steps; ++i) {
      const float t = static_cast<float>(i) / static_cast<float>(steps);
      auto [tree, box] = frame();
      screen.pointerMove(
        tree,
        box,
        from.x + (to.x - from.x) * t,
        from.y + (to.y - from.y) * t,
        true,
        1,
        engine
      );
    }
  }
  // A move with no button down, as the host flushes it each frame.
  bool hover(Vec2 at) {
    auto [tree, box] = frame();
    return screen.pointerMove(tree, box, at.x, at.y, false, 0, engine);
  }
  void release(Vec2 at) {
    auto [tree, box] = frame();
    screen.pointerUp(tree, box, at.x, at.y, engine);
  }
  void type(const std::string& text) {
    auto [tree, box] = frame();
    assert(screen.text(
      tree, box, {.op = TextOp::Insert, .text = text}, engine
    ));
  }
  bool command(TextOp op) {
    auto [tree, box] = frame();
    return screen.text(tree, box, {.op = op}, engine);
  }
  void key(Key k) {
    auto [tree, box] = frame();
    screen.key(tree, box, k, engine);
  }
  // A secondary press on a field opens the edit menu, as the host does.
  void openMenu(std::string_view name) {
    const Box b = boxOf(name);
    auto [tree, box] = frame();
    assert(screen.contextPress(
      tree, box, b.x + b.w / 2, b.y + b.h / 2, engine
    ));
    menu = host::editMenuActions(screen, tree, box, engine, kClip);
    menuField = screen.focus;
  }
  std::string text(const char* key) {
    return store.state(key, TextEdit{})->text;
  }
  std::string a11y() { return classic::classicA11yDump(store); }
  std::optional<float> pointer() {
    return *store.state("dock/pointer", std::optional<float>{});
  }
  // Runs live values to their ends, as frames would.
  void settle() {
    frame();
    for (int i = 0; i < 120 && store.valuesLive(); ++i) {
      clock += 1.0f / 60.0f;
      store.stepValues(clock);
    }
  }
  // Runs frames for a while, as the host's clock would.
  void advance(float seconds) {
    frame();
    for (const float end = clock + seconds; clock < end;) {
      clock += 1.0f / 60.0f;
      store.stepValues(clock);
    }
  }
  float clock = 0.0f;
};

glim::image::Image render(Store& store, Vec2 size) {
  glim::paint::Context ctx;
  ctx.setSize(size);
  ctx.beginFrame();
  host::LayerFeed feed;
  classic::paintClassicScene(ctx, feed, store);
  ctx.finish();
  const int w = static_cast<int>(size.x), h = static_cast<int>(size.y);
  glim::image::Image img = glim::image::Image::rgba8(w, h);
  glim::paint::rasterScene(ctx.scene(), w, h, img.rgba.data());
  return img;
}

// One block painted alone on a black raster.
glim::image::Image raster(const Block& block, Vec2 size) {
  glim::paint::Context ctx;
  ctx.setSize(size);
  ctx.beginFrame();
  {
    host::LayerFeed feed;
    host::ContextSink sink{ctx};
    paintTree(
      block, place(block, {0, size.x, 0, size.y}), Engine{}, sink, feed
    );
  }
  ctx.finish();
  const int w = static_cast<int>(size.x), h = static_cast<int>(size.y);
  glim::image::Image img = glim::image::Image::rgba8(w, h);
  glim::paint::rasterScene(ctx.scene(), w, h, img.rgba.data());
  return img;
}

// Pixels in the middle of the shelf's face where a and b differ by more
// than tolerance in any channel.
int shelfFaceDiffers(
  const glim::image::Image& a,
  const glim::image::Image& b,
  int tolerance
) {
  const classic::ShelfFrame f =
    classic::shelfFrame({}, classic::kScreen.y);
  const int w = static_cast<int>(classic::kScreen.x);
  int differs = 0;
  for (int y = static_cast<int>(f.back) + 4;
       y < static_cast<int>(f.front) - 4;
       ++y)
    for (int x = w / 2 - 200; x < w / 2 + 200; ++x) {
      const std::size_t i = static_cast<std::size_t>((y * w + x) * 4);
      bool any = false;
      for (std::size_t c = 0; c < 3; ++c)
        any = any || std::abs(
                       static_cast<int>(a.rgba[i + c]) -
                       static_cast<int>(b.rgba[i + c])
                     ) > tolerance;
      differs += any;
    }
  return differs;
}

void testDock() {
  using namespace classic;
  const DockMetrics m;
  // The bell: peak on the pointer, base at reach and beyond, falling
  // the whole way.
  assert(magnified(0, m) == m.peak);
  assert(
    magnified(m.reach, m) == m.base && magnified(400, m) == m.base
  );
  assert(magnified(-30, m) == magnified(30, m));
  for (float d = 0; d < m.reach; d += 5)
    assert(magnified(d, m) >= magnified(d + 5, m));

  // At rest: base icons, centered, the shelf padded around them.
  const DockLayout rest = dockLayout(9, 512, std::nullopt, m);
  assert(rest.slots.size() == 9);
  const float restWidth = 9 * m.base + 8 * m.gap;
  assert(near(rest.slots[0].x, 512 - restWidth / 2));
  assert(near(rest.left, rest.slots[0].x - m.pad));
  assert(near(rest.width, restWidth + 2 * m.pad));
  for (std::size_t i = 0; i < 9; ++i) {
    assert(rest.slots[i].size == m.base);
    assert(slotAt(rest, rest.slots[i].x + 1) == i);
  }
  assert(!slotAt(rest, rest.left - 1));

  // Over an icon: it grows the most, stays under the pointer, and
  // its neighbors grow less with distance.
  for (std::size_t k = 0; k < 9; ++k) {
    for (const float share : {0.1f, 0.5f, 0.9f}) {
      const float x = rest.slots[k].x + rest.slots[k].size * share;
      const DockLayout over = dockLayout(9, 512, x, m);
      assert(slotAt(over, x) == k);
      for (std::size_t i = 0; i < 9; ++i)
        assert(over.slots[i].size <= over.slots[k].size);
      // Icons stay in order, a gap apart.
      for (std::size_t i = 1; i < 9; ++i)
        assert(near(
          over.slots[i].x,
          over.slots[i - 1].x + over.slots[i - 1].size + m.gap
        ));
    }
  }
  // At the dock's ends the layout meets the rest layout: no jump as
  // the pointer comes in from outside.
  {
    const DockLayout left = dockLayout(9, 512, rest.slots[0].x, m);
    assert(near(left.slots[0].x, rest.slots[0].x));
    const DockLayout far = dockLayout(9, 512, rest.slots[0].x - 300, m);
    for (std::size_t i = 0; i < 9; ++i)
      assert(near(far.slots[i].x, rest.slots[i].x));
  }
}

// The menu bar's rules: a press opens a title's menu and closes it
// again, moving across titles while open switches menus, the pointer
// lights the item under it, and items enable by what the app can do.
void testMenus() {
  using namespace classic;
  const MenuState closed;
  const MenuState file = pressTitle(closed, 1);
  assert(file.open == 1u && !file.lit);
  assert(pressTitle(file, 1) == closed);
  assert(pressTitle(file, 2).open == 2u);
  assert(hoverTitle(closed, 2) == closed);
  assert(hoverTitle(file, 2).open == 2u && hoverTitle(file, 1) == file);
  const MenuState lit = hoverItem(file, 1, true);
  assert(lit.open == 1u && lit.lit == 1u);
  assert(hoverItem(lit, 0, false) == lit);
  assert(!hoverItem(lit, 1, false).lit);
  assert(hoverItem(closed, 0, true) == closed);
  assert(!hoverTitle(lit, 3).lit);

  const auto item =
    [](const std::vector<Menu>& menus, const char* label) {
      for (const Menu& m : menus)
        for (const MenuItem& i : m.items)
          if (i.label == label) return i;
      std::abort();
    };
  const std::vector<Menu> none = menuBarMenus({}, {});
  assert(none.size() == 6 && none[0].title == "Notes");
  assert(none[5].title == "Help");
  assert(item(none, "About Classic").enabled);
  assert(!item(none, "Quit Classic").enabled);
  assert(!item(none, "Cut").enabled && !item(none, "Undo").enabled);
  assert(
    !item(none, "Minimize").enabled &&
    !item(none, "Classic Help").enabled
  );
  const std::vector<Menu> some = menuBarMenus(
    {
      .edits = {TextAction::Undo, TextAction::Paste},
      .quit = true,
    },
    {}
  );
  assert(item(some, "Undo").enabled && item(some, "Paste").enabled);
  assert(!item(some, "Redo").enabled && !item(some, "Copy").enabled);
  assert(item(some, "Quit Classic").enabled);
  // Only the open menu's lit item lights, and only when enabled.
  const auto lights = [&](const MenuState& s) {
    std::vector<std::string> out;
    for (const Menu& m : menuBarMenus({.edits = {TextAction::Copy}}, s))
      for (const MenuItem& i : m.items)
        if (i.lit) out.push_back(i.label);
    return out;
  };
  assert(lights({}).empty());
  assert(
    (lights({.open = 2, .lit = 3}) == std::vector<std::string>{"Copy"})
  );
  assert(lights({.open = 2, .lit = 2}).empty());
  assert(lights({.open = 2}).empty());
  assert(
    (lights({.open = 1, .lit = 0}) ==
     std::vector<std::string>{"New Note"})
  );
  assert(editAction(MenuCommand::SelectAll) == TextAction::SelectAll);
  assert(!editAction(MenuCommand::Save));
}

// The menu bar, end to end: Edit reaches the field being edited though
// the menu took the press, File and Notes act, a press elsewhere closes
// the open menu, and Quit closes the window.
void testMenuBar() {
  Desk d;
  const auto menus = [&] {
    return *d.store.state("menus", classic::MenuState{});
  };
  d.tapOn("Title");
  d.type("Groceries");
  d.tapOn("menu/Edit");
  assert(menus().open == 2u);
  d.tapOn("menu/Edit/Select All");
  assert(!menus().open);
  d.tapOn("menu/Edit");
  d.tapOn("menu/Edit/Cut");
  assert(d.text("notes/title").empty() && clip() == "Groceries");
  d.tapOn("menu/Edit");
  d.tapOn("menu/Edit/Undo");
  assert(d.text("notes/title") == "Groceries");
  // Moving across the bar while open switches menus; the pointer
  // lights the item under it.
  d.tapOn("menu/File");
  const Box edit = d.boxOf("menu/Edit");
  assert(d.hover({edit.x + edit.w / 2, edit.y + edit.h / 2}));
  assert(menus().open == 2u);
  const Box copy = d.boxOf("menu/Edit/Copy");
  assert(d.hover({copy.x + copy.w / 2, copy.y + copy.h / 2}));
  assert(menus().lit == 3u);
  // A press elsewhere closes the menu and goes no further.
  d.press(900, 400);
  assert(!menus().open);
  // Escape (Cancel) closes the open menu from its focused title.
  d.tapOn("menu/Edit");
  assert(menus().open == 2u);
  const auto escape = host::mapKey(glim::shell::Key::Escape);
  assert(escape);
  d.key(*escape);
  assert(!menus().open);
  // File saves and starts a new note.
  d.tapOn("menu/File");
  d.tapOn("menu/File/Save");
  assert(has(classic::classicDump(d.store), "Saved, 0 words"));
  d.tapOn("menu/File");
  d.tapOn("menu/File/New Note");
  assert(d.text("notes/title").empty());
  assert(has(classic::classicDump(d.store), "New note"));
  // Disabled items take no press: Window's are not offered.
  d.tapOn("menu/Window");
  {
    auto [tree, box] = d.frame();
    for (const A11yNode& n : a11yNodes(tree, box, d.engine))
      assert(n.id.rfind("menu/Window/", 0) != 0);
  }
  d.press(900, 400);
  // About shows its panel until OK.
  d.tapOn("menu/Notes");
  d.tapOn("menu/Notes/About Classic");
  assert(has(classic::classicDump(d.store), "About Classic"));
  d.tapOn("OK");
  assert(!has(classic::classicDump(d.store), "About Classic"));
  d.tapOn("menu/Notes");
  d.tapOn("menu/Notes/Quit Classic");
  assert(d.closed);
}

// The bar and an open menu are frosted: their two backdrop plates form
// one run with nothing painted between, the menu's plate lies exactly
// under its sheet, and its shadow is cast before the run.
void testMenuFrost() {
  Desk d;
  d.tapOn("menu/File");
  auto [tree, box] = d.frame();
  OpsRecorder rec;
  host::LayerFeed feed;
  assert(paintTree(tree, box, d.engine, rec, feed) == FrostOrder::Ok);
  std::vector<std::size_t> plates;
  std::size_t shadow = rec.ops.size();
  for (std::size_t i = 0; i < rec.ops.size(); ++i) {
    const Op& o = rec.ops[i];
    if (o.kind == Op::Kind::PushBackdrop) plates.push_back(i);
    if (o.kind == Op::Kind::PushShadow && shadow == rec.ops.size())
      shadow = i;
  }
  assert(plates.size() == 2 && shadow < plates[0]);
  for (std::size_t i = plates[0]; i < plates[1]; ++i) {
    const Op::Kind k = rec.ops[i].kind;
    assert(
      k == Op::Kind::PushBackdrop || k == Op::Kind::Pop ||
      k == Op::Kind::Entry
    );
  }
  // On screen, the menu's plate starts under the File title, where its
  // sheet's first row is, as wide and as tall as the sheet (two rows
  // and its rim).
  const Box frost = rec.ops[plates[1]].box;
  const Box file = d.boxOf("menu/File");
  const Box first = d.boxOf("menu/File/New Note");
  assert(near(frost.x, file.x) && near(frost.y, file.y + file.h));
  assert(near(frost.x, first.x) && near(frost.w, first.w));
  assert(near(frost.h, 2 * classic::Look::kMenuRowH + 8));
  // Translucency lets the frost through: more of it, a lighter sheet.
  const classic::MenuLook clear =
    classic::menuLook({.translucency = 1});
  const classic::MenuLook solid =
    classic::menuLook({.translucency = 0});
  assert(
    clear.barAlpha < classic::menuLook({}).barAlpha &&
    solid.barAlpha > 0.9f
  );
  assert(clear.panelAlpha > clear.barAlpha && solid.panelAlpha <= 1.0f);
}

// The window shadows' sigmas in paint order: back to front.
std::vector<float> windowShadows(Desk& d) {
  auto [tree, box] = d.frame();
  OpsRecorder rec;
  host::LayerFeed feed;
  paintTree(tree, box, d.engine, rec, feed);
  std::vector<float> out;
  for (const Op& o : rec.ops)
    if (o.kind == Op::Kind::PushShadow) out.push_back(o.sigma);
  return out;
}

// The Dock's Settings opens the Settings window in front. Its sliders
// set the appearance: a step of Shadow size moves the window shadows up
// a tier. The window in front casts the front shadow, the other the
// back one; a title bar's release raises its window; Done closes it.
void testSettings() {
  Desk d;
  assert(!has(d.a11y(), "Shadow size"));
  d.tapOn("Settings");
  d.settle();
  const std::string open = d.a11y();
  assert(has(open, "Shadow size") && has(open, "Shadow darkness"));
  assert(has(open, "Menu translucency"));
  const auto desk = [&] {
    return *d.store.state("desk", classic::Desk{});
  };
  assert(classic::frontWindow(desk()) == classic::WindowId::Settings);
  // Stock: Notes behind (8), Settings in front (18).
  assert((windowShadows(d) == std::vector<float>{8, 18}));
  {
    auto [tree, box] = d.frame();
    for (const A11yNode& n : a11yNodes(tree, box, d.engine))
      if (n.id == "Shadow size") d.screen.focus = n.focusIndex;
  }
  d.key(Key::Right);
  assert(has(d.a11y(), "Shadow size * range=0.75/0..1"));
  assert((windowShadows(d) == std::vector<float>{16, 24}));
  // Darker shadows and clearer menus take the same path.
  {
    auto [tree, box] = d.frame();
    for (const A11yNode& n : a11yNodes(tree, box, d.engine))
      if (n.id == "Menu translucency" || n.id == "Shadow darkness")
        assert(dispatchPointer(
          tree,
          box,
          n.box.x + n.box.w / 2,
          n.box.y + n.box.h / 2,
          Event::borrow(Adjust{1}),
          d.engine
        ));
  }
  const classic::Appearance look = classic::appearanceIn(d.store);
  assert(near(look.shadowSize, 0.75f) && look.shadowDarkness > 0.5f);
  assert(look.translucency > 0.5f);
  // Releasing a drag on the Notes title bar brings Notes forward.
  const Box title = d.boxOf("Title");
  const Vec2 grip{title.x + 200, title.y - 46};
  d.drag(grip, {grip.x + 10, grip.y}, 2);
  assert(classic::frontWindow(desk()) == classic::WindowId::Settings);
  d.release({grip.x + 10, grip.y});
  assert(classic::frontWindow(desk()) == classic::WindowId::Notes);
  assert((windowShadows(d) == std::vector<float>{16, 24}));
  // Done closes Settings; the Dock's Notes brings Notes forward.
  d.tapOn("Done");
  assert(!has(d.a11y(), "Shadow size"));
  assert(classic::frontWindow(desk()) == classic::WindowId::Notes);
}

// The shelf mirrors the window about its back edge: a window point h px
// above that line lands h px into the shelf's depth, at the same x
// along the shelf. A window farther above than the shelf is deep shows
// nothing; nearer, its bottom edge's image comes in from the near edge
// and the image grows toward the back; over the shelf, only the part
// above the back edge shows.
void testWindowMirror() {
  using namespace classic;
  const DockLayout layout =
    dockLayout(dockApps().size(), kScreen.x / 2, std::nullopt, {});
  const Shelf s;
  const ShelfFrame f = shelfFrame(s, kScreen.y);
  const auto image = [&](float x, float gap) {
    const glim::Rect window{
      {x, f.back - gap - kNotesSize.y}, kNotesSize
    };
    return shelfReflection(window, layout, s, f);
  };
  const float home = (kScreen.x - kNotesSize.x) / 2;
  // Far: no image at all.
  assert(!image(home, s.depth));
  assert(!image(home, s.depth + 200));
  // Approaching: a band at the near edge, the bottom edge's image.
  const auto near10 = image(home, s.depth - 10);
  assert(near10 && near(near10->at.y, s.depth - 10));
  assert(near(near10->depth, 10));
  const auto half = image(home, s.depth / 2);
  assert(half && near(half->depth, s.depth / 2));
  // Touching the back edge: the image fills the shelf's depth.
  const auto touching = image(home, 0);
  assert(touching && near(touching->at.y, 0));
  assert(near(touching->depth, s.depth));
  // Over the shelf: the part above the back edge, clamped to the depth.
  const auto over = image(home, -50);
  assert(over && near(over->at.y, -50) && near(over->depth, s.depth));
  const auto low = image(home, 20 - kNotesSize.y);
  assert(low && near(low->depth, 20));
  assert(!image(home, -kNotesSize.y));
  // x follows the window 1:1: centered over the shelf, centered in it.
  assert(near(touching->at.x + kNotesSize.x / 2, layout.width / 2));
  assert(near(image(home + 120, 0)->at.x, touching->at.x + 120));
  assert(near(image(home - 300, 0)->at.x, touching->at.x - 300));
}

// The shelf lies with its near edge widest and on the screen's bottom;
// shelfY matches the toolkit's own transform for every depth.
void testShelf() {
  using namespace classic;
  const Shelf s;
  const Box box{0, 0, 200, s.depth};
  const glim::Mat4 m = transformMatrix(
    transform({.tilt = {s.tilt, 0}, .perspective = s.perspective}), box
  );
  const auto screen = [&](Vec2 p) {
    const glim::Vec3 q = glim::projectPlane(m, p);
    return Vec2{q.x / q.z, q.y / q.z};
  };
  for (const float local :
       {-s.depth / 2, -s.depth / 4, 0.0f, s.depth / 2})
    assert(
      std::fabs(
        screen({100, s.depth / 2 + local}).y - s.depth / 2 -
        shelfY(s, local)
      ) < 1e-3f
    );
  // Near edge wider than the far edge.
  const float nearW = screen({200, s.depth}).x - screen({0, s.depth}).x;
  const float farW = screen({200, 0}).x - screen({0, 0}).x;
  assert(nearW > farW + 20);
  // On any screen the front edge is the bottom; icons stand behind the
  // middle, above the front.
  for (const float h : {480.0f, 640.0f, 1117.0f}) {
    const ShelfFrame f = shelfFrame(s, h);
    assert(near(f.front, h));
    assert(f.baseline < f.middle && f.middle < f.front);
    assert(near(f.baseline, f.middle + shelfY(s, -s.depth * s.stand)));
  }
}

// The window drags by the pointer's travel and its title bar stays
// reachable: below the menu bar, above the bottom, partly on screen.
void testWindow() {
  using namespace classic;
  const WindowBounds b{
    .screen = {1024, 640},
    .size = {460, 290},
    .top = 22,
    .grip = 22,
  };
  const Vec2 home = windowHome(b);
  assert(near(home.x, (1024 - 460) / 2.0f) && home.y > b.top);
  assert(clampWindow(home, b).x == home.x);
  const Vec2 moved = dragWindow(home, {30, -12}, b);
  assert(near(moved.x, home.x + 30) && near(moved.y, home.y - 12));
  const Vec2 high = dragWindow(home, {0, -1000}, b);
  assert(near(high.y, b.top));
  const Vec2 low = dragWindow(home, {0, 1000}, b);
  assert(near(low.y, 640 - b.grip));
  const Vec2 left = dragWindow(home, {-2000, 0}, b);
  assert(near(left.x, b.keep - 460));
  const Vec2 right = dragWindow(home, {2000, 0}, b);
  assert(near(right.x, 1024 - b.keep));
}

// The default look is today's: menu, panel and window shadows keep
// their literals, so the goldens stay as they are.
void testAppearanceDefaults() {
  using namespace classic;
  const Appearance a;
  const auto is =
    [](ShadowLook s, float sigma, float y, std::uint32_t color) {
      return s.sigma == sigma && s.offsetY == y && s.color == color;
    };
  assert(is(shadowFor(Elevation::Menu, a), 8, 4, 0x00000060u));
  assert(is(shadowFor(Elevation::Panel, a), 14, 8, 0x00000070u));
  assert(is(shadowFor(Elevation::FrontWindow, a), 18, 12, 0x00000080u));
}

// paint snaps a shadow's sigma to 0/4/8/16/24: the size slider steps a
// quarter and climbs those tiers, none at 0; darkness scales the alpha;
// a window behind casts a softer, lighter shadow than the one in front.
void testShadowTiers() {
  using namespace classic;
  const auto snapped = [](float s) {
    if (s <= 0) return 0.0f;
    if (s < 6) return 4.0f;
    if (s < 12) return 8.0f;
    if (s < 20) return 16.0f;
    return 24.0f;
  };
  for (const Elevation e :
       {Elevation::Menu, Elevation::Panel, Elevation::FrontWindow}) {
    float last = -1;
    for (int k = 0; k <= 4; ++k) {
      const ShadowLook s =
        shadowFor(e, {.shadowSize = 0.25f * static_cast<float>(k)});
      assert(snapped(s.sigma) >= last);
      if (k > 0) assert(s.sigma > 0 && s.offsetY > 0);
      last = snapped(s.sigma);
    }
    assert(shadowFor(e, {.shadowSize = 0}).sigma == 0);
    assert(
      snapped(shadowFor(e, {.shadowSize = 1}).sigma) >
        snapped(shadowFor(e, {}).sigma) ||
      snapped(shadowFor(e, {}).sigma) == 24
    );
  }
  const auto alpha = [](ShadowLook s) { return s.color & 0xffu; };
  assert(
    alpha(shadowFor(Elevation::FrontWindow, {.shadowDarkness = 0})) == 0
  );
  assert(
    alpha(shadowFor(Elevation::FrontWindow, {.shadowDarkness = 1})) ==
    0xff
  );
  const ShadowLook front = shadowFor(Elevation::FrontWindow, {});
  const ShadowLook back = shadowFor(Elevation::BackWindow, {});
  assert(
    snapped(back.sigma) < snapped(front.sigma) &&
    alpha(back) < alpha(front)
  );
}

// The desk keeps windows back to front: opening or raising one brings
// it to the front and keeps the others' order; a closed window is not
// in front; a move clamps per window and pins it where it was put.
void testDesk() {
  using namespace classic;
  const DeskFrame f{.screen = {1024, 640}, .top = 22, .grip = 22};
  classic::Desk d = startDesk({460, 290});
  assert(d.windows.size() == 1 && frontWindow(d) == WindowId::Notes);
  const DeskWindow& notes = *findWindow(d, WindowId::Notes);
  assert(!notes.placed);
  assert(near(windowAt(notes, f).x, (1024 - 460) / 2.0f));
  d = openWindow(d, WindowId::Settings, {300, 200});
  assert(d.windows.size() == 2 && frontWindow(d) == WindowId::Settings);
  d = raiseWindow(d, WindowId::Notes);
  assert(
    d.windows[0].id == WindowId::Settings &&
    frontWindow(d) == WindowId::Notes
  );
  d = openWindow(d, WindowId::Settings, {999, 999});
  assert(
    d.windows.size() == 2 &&
    findWindow(d, WindowId::Settings)->size.x == 300
  );
  d = closeWindow(d, WindowId::Settings);
  assert(frontWindow(d) == WindowId::Notes && d.windows.size() == 2);
  d = closeWindow(d, WindowId::Notes);
  assert(!frontWindow(d));
  d = startDesk({460, 290});
  d = moveWindow(d, WindowId::Notes, {30, -12}, f);
  const Vec2 home =
    windowAt(*findWindow(startDesk({460, 290}), WindowId::Notes), f);
  const Vec2 moved = *findWindow(d, WindowId::Notes)->placed;
  assert(near(moved.x, home.x + 30) && near(moved.y, home.y - 12));
  d = moveWindow(d, WindowId::Notes, {0, -1000}, f);
  assert(near(findWindow(d, WindowId::Notes)->placed->y, f.top));
  // A pinned window stays in reach when the screen shrinks.
  const DeskFrame small{.screen = {400, 300}, .top = 22, .grip = 22};
  assert(
    windowAt(*findWindow(d, WindowId::Notes), small).x <= 400 - 80
  );
}

void testNotes() {
  using namespace classic;
  assert(wordCount("") == 0 && wordCount("  ") == 0);
  assert(
    wordCount("milk") == 1 && wordCount(" milk  eggs\tbread\n") == 3
  );
  assert(noteStatus({}, std::nullopt) == "New note");
  assert(noteStatus({"a", "one two"}, std::nullopt) == "2 words");
  assert(noteStatus({"a", "one"}, std::nullopt) == "1 word");
  assert(noteStatus({"a", "one"}, Note{"a", "one"}) == "Saved, 1 word");
  assert(noteStatus({"a", "one!"}, Note{"a", "one"}) == "1 word");
}

// Paint and hit testing agree under the shelf's 3D tilt: in the whole
// desktop, every point below the icons that the shelf covers hits it,
// and every point it leaves bare does not, across its untransformed
// box too.
void testShelfHit() {
  const Vec2 size = classic::kScreen;
  const int w = static_cast<int>(size.x), h = static_cast<int>(size.y);
  classic::DockView v{
    .screen = size,
    .layout = classic::dockLayout(
      classic::dockApps().size(), size.x / 2, std::nullopt, {}
    ),
  };
  const glim::image::Image img = raster(classic::dockShelf(v), size);
  Desk d;
  auto [tree, box] = d.frame();
  const float below = classic::dockBaseline(size) + 1;
  int covered = 0, agree = 0, total = 0;
  for (int y = static_cast<int>(below); y < h - 1; ++y)
    for (int x = 1; x < w - 1; x += 2) {
      // The raster starts black; the shelf's palest, most see-through
      // part still lifts red past 0x20. Pixels on an edge, part
      // covered, are skipped: only clear calls count.
      const auto red = [&](int px, int py) {
        return img.rgba[static_cast<std::size_t>((py * w + px) * 4)];
      };
      const int a = red(x, y);
      bool edge = false;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
          const int n = red(x + dx, y + dy);
          edge = edge || (n > 0 && n < 0x20) || ((n > 0) != (a > 0));
        }
      if (edge) continue;
      const HitAt at = hitWithBox(
        tree,
        box,
        static_cast<float>(x) + 0.5f,
        static_cast<float>(y) + 0.5f,
        d.engine
      );
      const bool onShelf = at.node && at.box.w == v.layout.width &&
                           at.box.h == classic::Shelf{}.depth;
      covered += a > 0;
      agree += onShelf == (a > 0);
      ++total;
    }
  std::cout << "shelf hit agrees " << agree << "/" << total
            << " covered " << covered << "\n";
  assert(covered > 2000 && agree == total);
}

// The window's image is cut to the shelf's plane inside the shelf's
// tilt, and a window too far above the shelf builds no mirror at all.
void testMirrorView() {
  using namespace classic;
  const Vec2 size = kScreen;
  const Shelf s;
  DockView v{
    .screen = size,
    .layout =
      dockLayout(dockApps().size(), size.x / 2, std::nullopt, {}),
  };
  const auto cuts = [&] {
    const Block tree = dock(v);
    OpsRecorder rec;
    host::LayerFeed feed;
    paintTree(
      tree, place(tree, {0, size.x, 0, size.y}), Engine{}, rec, feed
    );
    int tilts = 0, planes = 0;
    for (const Op& o : rec.ops) {
      tilts += o.kind == Op::Kind::PushTransform && o.matrix.is3D();
      if (o.kind == Op::Kind::PushClip && o.box.w == v.layout.width &&
          o.box.h == s.depth) {
        assert(tilts == 2);
        ++planes;
      }
    }
    return planes;
  };
  assert(cuts() == 0);
  v.mirrors = {
    {lines("Notes"),
     kNotesSize,
     ShelfReflection{{120, 30}, s.depth - 30}}
  };
  assert(cuts() == 1);
}

// The shelf is opaque: a window behind it does not show through.
void testShelfOpaque() {
  using namespace classic;
  const DockView v{
    .screen = kScreen,
    .layout =
      dockLayout(dockApps().size(), kScreen.x / 2, std::nullopt, {}),
  };
  const Block behind =
    art(WindowFrame{.width = kScreen.x, .height = kScreen.y});
  const int seen = shelfFaceDiffers(
    raster(dockShelf(v), kScreen),
    raster(stack(behind, dockShelf(v)), kScreen),
    1
  );
  std::cout << "shelf shows through " << seen << " px\n";
  assert(seen == 0);
}

// A window sunk behind the shelf deeper than the shelf is deep still
// mirrors its part above the back edge: the image fades from the mirror
// line, not from the window's own bottom edge.
void testMirrorBehind() {
  using namespace classic;
  const Shelf s;
  const ShelfFrame f = shelfFrame(s, kScreen.y);
  DockView v{
    .screen = kScreen,
    .layout =
      dockLayout(dockApps().size(), kScreen.x / 2, std::nullopt, {}),
  };
  const float sunk = s.depth + 40;
  const glim::Rect window{
    {(kScreen.x - kNotesSize.x) / 2, f.back + sunk - kNotesSize.y},
    kNotesSize
  };
  const glim::image::Image bare = raster(dock(v), kScreen);
  const auto r = shelfReflection(window, v.layout, s, f);
  assert(r);
  v.mirrors = {
    {art(WindowFrame{.width = kNotesSize.x, .height = kNotesSize.y}),
     kNotesSize,
     *r}
  };
  const int mirrored =
    shelfFaceDiffers(bare, raster(dock(v), kScreen), 2);
  std::cout << "mirror behind the shelf " << mirrored << " px\n";
  assert(mirrored > 2000);
}

void testText() {
  Desk d;
  // Tap the title, type, and Tab on to the body.
  d.tapOn("Title");
  d.type("Groceries");
  assert(d.text("notes/title") == "Groceries");
  d.key(Key::Next);
  d.type("Milk and eggs");
  assert(d.text("notes/body") == "Milk and eggs");
  assert(has(classic::classicDump(d.store), "3 words"));
  // Tapping goes back to the title.
  d.tapOn("Title");
  d.type("!");
  assert(d.text("notes/title").find('!') != std::string::npos);
  assert(d.command(TextOp::Undo));
  assert(d.text("notes/title") == "Groceries");
  assert(d.command(TextOp::Redo));
  assert(d.command(TextOp::Undo));

  // Select all and cut through the edit menu, then paste in the body.
  d.openMenu("Title");
  assert(d.command(TextOp::SelectAll));
  d.openMenu("Title");
  assert(has(classic::classicDump(d.store), "Notes"));
  {
    auto [tree, box] = d.frame();
    std::ostringstream os;
    dump(os, tree, box, d.engine);
    assert(has(os.str(), "Cut") && has(os.str(), "Copy"));
  }
  d.tapOn("Cut");
  assert(d.text("notes/title").empty() && clip() == "Groceries");
  assert(!d.screen.menuAt);
  d.tapOn("Body");
  d.openMenu("Body");
  d.tapOn("Paste");
  assert(has(d.text("notes/body"), "Groceries"));
  assert(d.command(TextOp::Undo));
  assert(d.text("notes/body") == "Milk and eggs");

  // Save marks the note; an edit clears the mark.
  d.tapOn("Save");
  assert(has(classic::classicDump(d.store), "Saved, 3 words"));
  d.tapOn("Body");
  d.type(" now");
  assert(!has(classic::classicDump(d.store), "Saved"));

  // The password is never shown, read out, cut or copied.
  d.tapOn("Password");
  d.type("hunter2");
  assert(d.text("notes/password") == "hunter2");
  const std::string a11y = d.a11y();
  assert(!has(a11y, "hunter2") && has(a11y, "•••••••"));
  assert(!has(classic::classicDump(d.store), "hunter2"));
  d.openMenu("Password");
  for (TextAction a : d.menu)
    assert(a != TextAction::Cut && a != TextAction::Copy);
}

void testDockInput() {
  Desk d;
  const std::string start = d.a11y();
  assert(has(start, "Files") && has(start, "Trash"));
  assert(has(start, "Notes * value=running"));
  assert(!has(start, "Web * value=running"));
  const classic::DockLayout rest = classic::dockLayout(
    classic::dockApps().size(), classic::kScreen.x / 2, std::nullopt, {}
  );
  const float baseline = classic::dockBaseline(classic::kScreen);
  const auto centerOf = [&](std::size_t i) {
    return Vec2{
      rest.slots[i].x + rest.slots[i].size / 2,
      baseline - rest.slots[i].size / 2,
    };
  };
  // Pressing on the Web icon magnifies around it; scrubbing to Photos
  // moves the bulge; releasing there opens Photos.
  d.drag(centerOf(1), centerOf(1), 0);
  assert(d.pointer() && near(*d.pointer(), centerOf(1).x));
  d.settle();
  const Box web = d.boxOf("Web");
  assert(web.w > rest.slots[1].size + 20);
  d.drag(centerOf(1), centerOf(4), 6);
  const Box photos = d.boxOf("Photos");
  assert(photos.w > d.boxOf("Web").w);
  d.release({centerOf(4).x, centerOf(4).y});
  assert(!d.pointer());
  d.settle();
  assert(has(d.a11y(), "Photos * value=running"));
  assert(!has(d.a11y(), "Web * value=running"));
  assert(near(d.boxOf("Web").w, rest.slots[1].size));
  // A drag that leaves the Dock lets the icons settle.
  d.drag(centerOf(2), {centerOf(2).x, 200}, 4);
  assert(!d.pointer());
  d.release({centerOf(2).x, 200});
  assert(!has(d.a11y(), "Mail * value=running"));
  // A drag pressed on the wallpaper that enters the Dock is not the
  // Dock's: no scrub, and releasing on an icon opens nothing.
  d.drag({centerOf(2).x, 300}, centerOf(2), 4);
  assert(!d.pointer());
  d.release(centerOf(2));
  assert(!has(d.a11y(), "Mail * value=running"));
  // A tap opens; the keyboard opens the focused icon too.
  d.tapOn("Clock");
  assert(has(d.a11y(), "Clock * value=running"));
  {
    auto [tree, box] = d.frame();
    for (const A11yNode& n : a11yNodes(tree, box, d.engine))
      if (n.id == "Music") d.screen.focus = n.focusIndex;
  }
  d.key(Key::Activate);
  assert(has(d.a11y(), "Music * value=running"));
}

// Left and Right move focus between neighbouring Dock icons. The icons
// share one layout origin and stand where their translates put them, so
// focus follows where they show.
void testDockKeys() {
  Desk d;
  const std::vector<classic::DockApp>& apps = classic::dockApps();
  const auto focusOf = [&d](const std::string& name) {
    auto [tree, box] = d.frame();
    for (const A11yNode& n : a11yNodes(tree, box, d.engine))
      if (n.id == name) return n.focusIndex;
    return -1;
  };
  d.screen.focus = focusOf(apps[1].name);
  d.key(Key::Right);
  assert(d.screen.focus == focusOf(apps[2].name));
  d.key(Key::Left);
  d.key(Key::Left);
  assert(d.screen.focus == focusOf(apps[0].name));
  d.screen.focus = focusOf(apps.back().name);
  d.key(Key::Left);
  assert(d.screen.focus == focusOf(apps[apps.size() - 2].name));
}

// The bell grows in as the pointer enters the Dock and shrinks back
// as it leaves; a launched icon bounces and comes back to its place.
void testDockEasing() {
  Desk d;
  const classic::DockLayout rest = classic::dockLayout(
    classic::dockApps().size(), classic::kScreen.x / 2, std::nullopt, {}
  );
  const float baseline = classic::dockBaseline(classic::kScreen);
  const Vec2 web{
    rest.slots[1].x + rest.slots[1].size / 2,
    baseline - rest.slots[1].size / 2,
  };
  const float restW = rest.slots[1].size;
  assert(d.hover(web));
  d.advance(0.05f);
  const float entering = d.boxOf("Web").w;
  d.settle();
  const float full = d.boxOf("Web").w;
  assert(full > restW + 20);
  assert(entering > restW + 1 && entering < full - 1);
  assert(d.hover({web.x, 200}));
  d.advance(0.05f);
  const float leaving = d.boxOf("Web").w;
  assert(leaving > restW + 1 && leaving < full - 1);
  d.settle();
  assert(near(d.boxOf("Web").w, restW));

  const float restY = d.boxOf("Clock").y;
  {
    auto [tree, box] = d.frame();
    for (const A11yNode& n : a11yNodes(tree, box, d.engine))
      if (n.id == "Clock") d.screen.focus = n.focusIndex;
  }
  d.key(Key::Activate);
  d.advance(0.2f);
  assert(d.boxOf("Clock").y < restY - 10);
  d.settle();
  assert(near(d.boxOf("Clock").y, restY));
}

// The Dock magnifies under a hovering pointer as under a pressed one,
// settles when it moves off the Dock or out of the window, and a press
// after hovering still scrubs and launches.
void testDockHover() {
  Desk d;
  const classic::DockLayout rest = classic::dockLayout(
    classic::dockApps().size(), classic::kScreen.x / 2, std::nullopt, {}
  );
  const float baseline = classic::dockBaseline(classic::kScreen);
  const auto centerOf = [&](std::size_t i) {
    return Vec2{
      rest.slots[i].x + rest.slots[i].size / 2,
      baseline - rest.slots[i].size / 2,
    };
  };
  assert(d.hover(centerOf(1)));
  assert(d.pointer() && near(*d.pointer(), centerOf(1).x));
  d.settle();
  assert(d.boxOf("Web").w > rest.slots[1].size + 20);
  assert(d.hover(centerOf(4)));
  assert(d.boxOf("Photos").w > d.boxOf("Web").w);
  assert(d.hover({centerOf(4).x, 200}));
  assert(!d.pointer());
  d.settle();
  assert(near(d.boxOf("Photos").w, rest.slots[4].size));
  assert(d.hover(centerOf(2)) && d.pointer());
  assert(d.screen.pointerLeave(d.engine));
  assert(!d.pointer());
  assert(d.hover(centerOf(5)));
  d.drag(centerOf(5), centerOf(6), 3);
  d.release(centerOf(6));
  assert(has(d.a11y(), "Clock * value=running"));
}

// The window's own buttons show while the pointer is over the
// top-left corner, over the menu bar, and hide when it moves on or
// leaves the window.
void testWindowButtons() {
  Desk d;
  assert(d.hover({10, 10}));
  assert(d.buttons == std::vector<bool>{true});
  assert(d.hover({70, 20}));
  assert(d.buttons.back());
  assert(d.hover({200, 10}));
  assert(d.buttons.size() == 3 && !d.buttons.back());
  assert(d.hover({5, 5}) && d.buttons.back());
  assert(d.screen.pointerLeave(d.engine) && !d.buttons.back());
  // The corner draws nothing and takes no press: the host drags the
  // window from there as from the rest of the menu bar.
  {
    auto [tree, box] = d.frame();
    assert(!d.screen.pointerDown(tree, box, 10, 10, 1, d.engine));
    assert(!d.screen.pointerDown(tree, box, 400, 10, 1, d.engine));
  }
  assert(d.hover({10, 10}) && d.buttons.back());
}

// The caret paints on the focused field, wherever the window sits.
void testCaret() {
  Desk d;
  d.tapOn("Body");
  d.type("milk");
  auto [tree, box] = d.frame();
  const Box field = d.boxOf("Body");
  OpsRecorder rec;
  paintCaret(tree, box, d.screen.focus, rec, d.engine);
  assert(rec.ops.size() == 1);
  const Box caret = rec.ops[0].box;
  assert(caret.x >= field.x && caret.x + caret.w <= field.x + field.w);
  assert(caret.y >= field.y && caret.y + caret.h <= field.y + field.h);
}

// Dragging the title bar moves the window, its fields and the shelf's
// mirror of it; a drag past the menu bar stops there.
void testWindowDrag() {
  Desk d;
  const Box title = d.boxOf("Title");
  const Box save = d.boxOf("Save");
  const Vec2 grip{title.x + 200, title.y - 46};
  d.drag(grip, {grip.x + 60, grip.y + 40}, 5);
  d.release({grip.x + 60, grip.y + 40});
  const Box movedTitle = d.boxOf("Title");
  assert(
    near(movedTitle.x, title.x + 60) && near(movedTitle.y, title.y + 40)
  );
  assert(near(d.boxOf("Save").x, save.x + 60));
  // The caret follows the moved field.
  d.tapOn("Title");
  {
    auto [tree, box] = d.frame();
    OpsRecorder rec;
    paintCaret(tree, box, d.screen.focus, rec, d.engine);
    assert(rec.ops.size() == 1 && rec.ops[0].box.x >= movedTitle.x);
  }
  // The window lands where the drag left it.
  const auto placed = [&] {
    const classic::Desk desk = *d.store.state("desk", classic::Desk{});
    return findWindow(desk, classic::WindowId::Notes)->placed.value();
  };
  const glim::Vec2 at = placed();
  assert(
    near(at.x, (classic::kScreen.x - classic::kNotesSize.x) / 2 + 60)
  );
  const Vec2 g2{movedTitle.x + 200, movedTitle.y - 46};
  d.drag(g2, {g2.x, g2.y - 500}, 5);
  d.release({g2.x, g2.y - 500});
  assert(near(placed().y, 22));
}

// The desktop lays out for the window's real size: the size the paint
// context reports reaches the next build, and the Dock's front edge
// stays on the bottom.
void testLiveSize() {
  Store store;
  glim::paint::Context ctx;
  ctx.setSize({1280, 900});
  ctx.beginFrame();
  classic::prepareClassic(ctx, store);
  ctx.finish();
  Engine e = host::measureEngine();
  e.store = store;
  assert(near(classic::screenSize(rootScope(e)).y, 900));
  const classic::ShelfFrame f = classic::shelfFrame({}, 900);
  assert(near(classic::dockBaseline({1280, 900}), f.baseline));
}

// Hover repaints the whole desktop each frame, so its cost is the
// scene's: the icons' mirrors are one copy of the row, one isolate, not
// one per icon.
// The photo covers the screen, so nothing paints under it; with no
// photo the wash is the wallpaper.
void testWallpaper() {
  struct Count {
    int gradients = 0;
    int images = 0;
  };
  const auto paint = [](const classic::Photo& photo) {
    Count n;
    AnySink sink;
    sink.sink = &n;
    sink.fillGradientFn =
      [](void* s, const Box&, int, std::uint32_t, std::uint32_t, const std::string&) {
        ++static_cast<Count*>(s)->gradients;
      };
    sink.imageFn =
      [](void* s, const Box&, std::uint32_t, bool, const std::string&) {
        ++static_cast<Count*>(s)->images;
      };
    sink.pushClipFn = [](void*, const Box&) {};
    sink.popFn = [](void*) {};
    classic::Wallpaper{.photo = photo}.paint(
      {0, 0, 1024, 640}, sink, Engine{}
    );
    return n;
  };
  const Count photo = paint({.id = 1, .width = 400, .height = 300});
  assert(photo.images == 1 && photo.gradients == 0);
  const Count bare = paint({});
  assert(bare.images == 0 && bare.gradients == 1);
}

void testMirrorCost() {
  Store store;
  classic::stageGolden(store);
  glim::paint::Context ctx;
  ctx.setSize(classic::kScreen);
  ctx.beginFrame();
  host::LayerFeed feed;
  classic::paintClassicScene(ctx, feed, store);
  ctx.finish();
  const glim::paint::Stats stats =
    glim::paint::encode(ctx.scene()).stats;
  std::cout << "classic isolates " << stats.isolateCount
            << " instances " << stats.instances << "\n";
  // 3 for the shelf's mirrors and 5 for the menu bar's frost (its plate
  // and blur passes), measured 2026-12-01, plus 2 of headroom.
  assert(stats.isolateCount <= 10);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 2 && std::string(argv[1]) == "--golden") {
    Store store;
    classic::stageGolden(store);
    return glim::image::matchCpuGolden(
             render(store, classic::kScreen),
             argv[2],
             argv[0],
             "classic"
           )
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
  }
  // The File menu open over the desktop, its Save item lit.
  if (argc > 2 && std::string(argv[1]) == "--golden-menu") {
    Store store;
    classic::stageMenu(store);
    return glim::image::matchCpuGolden(
             render(store, classic::kScreen),
             argv[2],
             argv[0],
             "classic menu"
           )
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
  }
  // The window's image entering the shelf: its bottom edge half the
  // shelf's depth above the back edge.
  if (argc > 2 && std::string(argv[1]) == "--golden-mirror") {
    Store store;
    classic::stageWindowAbove(store, classic::Shelf{}.depth / 2);
    return glim::image::matchCpuGolden(
             render(store, classic::kScreen),
             argv[2],
             argv[0],
             "classic mirror"
           )
             ? EXIT_SUCCESS
             : EXIT_FAILURE;
  }
  // Headless eyeball: --paint out.png [gap] renders the golden's scene,
  // with the window's bottom edge gap px above the shelf if given.
  if (argc > 2 && std::string(argv[1]) == "--paint") {
    Store store;
    if (argc > 3)
      classic::stageWindowAbove(store, std::stof(argv[3]));
    else
      classic::stageGolden(store);
    if (!glim::image::Png::write(
          argv[2], render(store, classic::kScreen)
        ))
      return EXIT_FAILURE;
    std::cout << "wrote " << argv[2] << "\n";
    return EXIT_SUCCESS;
  }
  testDock();
  testShelf();
  testWindowMirror();
  testWindow();
  testDesk();
  testAppearanceDefaults();
  testShadowTiers();
  testNotes();
  testShelfHit();
  testMirrorView();
  testShelfOpaque();
  testMirrorBehind();
  testText();
  testDockInput();
  testDockHover();
  testDockKeys();
  testDockEasing();
  testWindowButtons();
  testMenus();
  testMenuBar();
  testMenuFrost();
  testSettings();
  testCaret();
  testWindowDrag();
  testLiveSize();
  testWallpaper();
  testMirrorCost();
  // Determinism: the scene renders identically twice.
  {
    Store a, b;
    classic::stageGolden(a);
    classic::stageGolden(b);
    assert(
      render(a, classic::kScreen).rgba ==
      render(b, classic::kScreen).rgba
    );
  }
  std::cout << "classic_test ok\n";
  return EXIT_SUCCESS;
}
