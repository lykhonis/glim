#include <cmath>
#include <vector>

#include "test_helpers.h"

using namespace glim::toolkit;

namespace {

struct Seen {
  Box box{0, 0, 0, 0};
  float x = -1;
  float y = -1;
  int hits = 0;
};

// Records the box and the event point handleAt receives.
struct Probe {
  Seen* seen;
  const char* kind() const { return "Probe"; }
  Box place(Constraints c, const Engine&) const { return resolveSize(50.0f, 20.0f, c); }
  bool handleAt(const Box& b, const Event& ev) const {
    auto d = ev.as<PointerDown>();
    if (!d) return false;
    *seen = {b, d->get().x, d->get().y, seen->hits + 1};
    return true;
  }
};

// Sums the screen reader's increment / decrement steps it receives.
struct Stepper {
  int* value;
  const char* kind() const { return "Stepper"; }
  Box place(Constraints c, const Engine&) const { return resolveSize(50.0f, 20.0f, c); }
  bool handleAt(const Box&, const Event& ev) const {
    auto a = ev.as<Adjust>();
    if (!a) return false;
    *value += a->get().step;
    return true;
  }
};

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

struct Inputs {
  std::vector<LayerInput> seen;
  LayerInputFn fn() {
    return [this](const LayerInput& in) {
      seen.push_back(in);
      return true;
    };
  }
};

bool press(const Block& tree, const Box& box, float x, float y) {
  return dispatchPointer(tree, box, x, y, Event::borrow(PointerDown{x, y}));
}

}  // namespace

void test_hit() {
  Store store;
  // Translate moves children: they hit where they paint, in their own space.
  {
    Seen seen;
    Block tree = column(translate(100, 50), toBlock(Probe{&seen}));
    Box tb = place(tree, {0, 720, 0, 480});
    assert(!press(tree, tb, 10, 5));
    assert(press(tree, tb, 110, 55));
    assert(seen.hits == 1 && near(seen.x, 10) && near(seen.y, 5));
    assert(seen.box.x == 0 && seen.box.y == 0);
    assert(focusAt(tree, tb, 110, 55) == 0);
    assert(focusAt(tree, tb, 10, 5) == -1);
    assert(dispatchCaptured(tree, tb, 0, Event::borrow(PointerDown{120, 60})));
    assert(near(seen.x, 20) && near(seen.y, 10));
  }
  // The hit carries its target's walk path; a miss carries none.
  {
    Seen first, second;
    Block tree = column(translate(100, 50), toBlock(Probe{&first}), toBlock(Probe{&second}));
    Box tb = place(tree, {0, 720, 0, 480});
    assert((hitWithBox(tree, tb, 110, 75).path == std::vector<int>{1}));
    assert((hitWithBox(tree, tb, 110, 55).path == std::vector<int>{0}));
    assert(hitWithBox(tree, tb, 10, 5).path.empty());
  }
  // Rotate 90 degrees clockwise about the top-left corner: local (30, 10)
  // paints at (-10, 30).
  {
    Seen seen;
    Block tree = column(transform({.rotate = 90, .anchor = {0, 0}}), toBlock(Probe{&seen}));
    Box tb = place(tree, {0, 720, 0, 480});
    assert(press(tree, tb, -10, 30));
    assert(near(seen.x, 30) && near(seen.y, 10));
    assert(!press(tree, tb, 45, 10));
    assert(seen.hits == 1);
  }
  // Nested: the outer translate applies before the inner rotate.
  {
    Seen seen;
    Block tree = column(
      translate(200, 0), column(transform({.rotate = 90, .anchor = {0, 0}}), toBlock(Probe{&seen}))
    );
    Box tb = place(tree, {0, 720, 0, 480});
    assert(press(tree, tb, 190, 30));
    assert(near(seen.x, 30) && near(seen.y, 10));
  }
  // A11y frames follow the same transforms: a screen reader's tap at the
  // centre of each frame lands on the node, and a translate moves the frame.
  {
    Seen seen;
    Block plain = toBlock(Probe{&seen});
    const Box own = a11yNodes(plain, place(plain, {0, 720, 0, 480})).back().box;
    Block moved = column(translate(100, 50), toBlock(Probe{&seen}));
    const Box mb = a11yNodes(moved, place(moved, {0, 720, 0, 480})).back().box;
    assert(near(mb.x, own.x + 100) && near(mb.y, own.y + 50) && near(mb.w, own.w));
    Block tree = column(
      translate(200, 0), column(transform({.rotate = 90, .anchor = {0, 0}}), toBlock(Probe{&seen}))
    );
    Box tb = place(tree, {0, 720, 0, 480});
    const Box rb = a11yNodes(tree, tb).back().box;
    assert(near(rb.w, own.h) && near(rb.h, own.w));
    assert(press(tree, tb, rb.x + rb.w * 0.5f, rb.y + rb.h * 0.5f));

    int value = 0;
    Block stepper = column(transform({.rotate = 90, .anchor = {0, 0}}), toBlock(Stepper{&value}));
    Box sb = place(stepper, {0, 720, 0, 480});
    const Box fb = a11yNodes(stepper, sb).back().box;
    const float cx = fb.x + fb.w * 0.5f;
    const float cy = fb.y + fb.h * 0.5f;
    assert(dispatchPointer(stepper, sb, cx, cy, Event::borrow(Adjust{1})));
    assert(dispatchPointer(stepper, sb, cx, cy, Event::borrow(Adjust{1})));
    assert(dispatchPointer(stepper, sb, cx, cy, Event::borrow(Adjust{-1})));
    assert(value == 1);

    // A node's own translate moves its children, not its own frame.
    Block card = tap(toBlock(Probe{&seen}), [] {}, semantic("card"), translate(100, 50));
    const Box cb = place(card, {0, 720, 0, 480});
    const std::vector<A11yNode> cards = a11yNodes(card, cb);
    assert(cards.front().id == "card" && near(cards.front().box.x, cb.x));
    assert(near(cards.front().box.y, cb.y) && near(cards.back().box.x, own.x + 100));
  }
  // Each focusable a11y node knows its focus index, the one focusAt and
  // Screen::focus use; the shell maps OS focus back through it.
  {
    Seen seen;
    Block tree =
      column(lines("Title"), toBlock(Probe{&seen}), translate(0, 30), toBlock(Probe{&seen}));
    Box tb = place(tree, {0, 720, 0, 480});
    int checked = 0;
    for (const A11yNode& n : a11yNodes(tree, tb)) {
      if (!n.focusable) {
        assert(n.focusIndex == -1);
        continue;
      }
      assert(focusAt(tree, tb, n.box.x + n.box.w * 0.5f, n.box.y + n.box.h * 0.5f) == n.focusIndex);
      ++checked;
    }
    assert(checked == 2);
  }
  // Scroll is layout: the box moves, the point stays in window space.
  {
    Seen seen;
    State<float> off = store.make<float>(22.0f);
    Block tree = roll(
      vertical(), scrollOffset(off), lines("a"), lines("b"), lines("c"), toBlock(Probe{&seen})
    );
    Box tb = place(tree, {0, 720, 0, 40});
    assert(press(tree, tb, 5, 25));
    assert(seen.box.y == 20 && near(seen.x, 5) && near(seen.y, 25));
  }
  // Wheel finds a roll where its translated parent paints it.
  {
    Screen scr;
    State<float> off = store.make<float>(0.0f);
    auto filler = [](int i) { return lines("filler" + std::to_string(i)); };
    Block tree = column(translate(0, 200), roll(vertical(), scrollOffset(off), list(12, filler)));
    Box tb = place(tree, {0, 720, 0, 100});
    assert(!scr.wheel(tree, tb, 4, 300, 0, 10, Engine{}));
    assert(scr.wheel(tree, tb, 4, 250, 0, 10, Engine{}));
    assert(*off == 10.0f);
  }
  // Layer input arrives in component space under a translated host.
  {
    Inputs in;
    Block tree = column(translate(40, 30), pad(10), layer({.onInput = in.fn()}));
    Box tb = place(tree, {0, 720, 0, 480});
    assert(press(tree, tb, 60, 50));
    assert(in.seen.size() == 1 && in.seen[0].phase == LayerInput::Phase::Down);
    assert(near(in.seen[0].x, 10) && near(in.seen[0].y, 10));
    assert(in.seen[0].width == 320 && in.seen[0].height == 180);
    assert(dispatchPointer(tree, tb, 70, 60, Event::borrow(PointerMove{70, 60, true})));
    assert(!dispatchPointer(tree, tb, 70, 60, Event::borrow(PointerMove{70, 60, false})));
    assert(dispatchPointer(tree, tb, 70, 60, Event::borrow(PointerUp{70, 60})));
    assert(in.seen.size() == 3 && in.seen[2].phase == LayerInput::Phase::Up);
    assert(near(in.seen[2].x, 20) && near(in.seen[2].y, 20));
  }
  // Rotated host: (0, 0) of a layer rotated 90 degrees about its corner paints at (0, 0)
  // and its local (10, 0) at (0, 10).
  {
    Inputs in;
    Block tree = column(transform({.rotate = 90, .anchor = {0, 0}}), layer({.onInput = in.fn()}));
    Box tb = place(tree, {0, 720, 0, 480});
    assert(!press(tree, tb, 10, 1));
    assert(press(tree, tb, -1, 10));
    assert(near(in.seen[0].x, 10) && near(in.seen[0].y, 1));
  }
  // Scrolled host: the wheel over a layer goes to the layer, elsewhere to the roll.
  {
    Inputs in;
    Screen scr;
    State<float> off = store.make<float>(0.0f);
    Block tree = roll(vertical(), scrollOffset(off), layer({.onInput = in.fn()}), layer(), layer());
    Box tb = place(tree, {0, 720, 0, 200});
    assert(scr.wheel(tree, tb, 5, 190, 0, 50, Engine{}));
    assert(*off == 50.0f && in.seen.empty());
    assert(scr.wheel(tree, tb, 20, 100, 0, 7, Engine{}));
    assert(*off == 50.0f && in.seen.size() == 1);
    assert(in.seen[0].phase == LayerInput::Phase::Wheel && in.seen[0].dy == 7);
    assert(near(in.seen[0].x, 20) && near(in.seen[0].y, 150));
    assert(scr.pointerDown(tree, tb, 30, 10, 1, Engine{}));
    assert(in.seen.size() == 2 && near(in.seen[1].y, 60));
  }
  // Non-pointer events reach a layer unmapped and are not input.
  {
    Inputs in;
    Block tree = layer({.onInput = in.fn()});
    Box tb = place(tree, {0, 720, 0, 480});
    assert(focusAt(tree, tb, 5, 5) == 0);
    assert(dispatchCaptured(tree, tb, 0, Event::borrow(Activate{})));
    assert(in.seen.empty());
    assert(!layerInput(tb, Event::borrow(KeyPress{})));
  }
  // An explicit image wins over the ambient layer.
  {
    TestFeed feed{.id = 9};
    for (std::uint32_t image : {0u, 4u}) {
      OpsRecorder rec;
      Block tree = layer({.image = image});
      Box tb = place(tree, {0, 720, 0, 480});
      paintTree(tree, tb, Engine{}, rec, feed);
      std::uint32_t drawn = 0;
      for (const auto& o : rec.ops) {
        if (o.kind == Op::Kind::Image) drawn = o.image;
      }
      assert(drawn == (image != 0 ? image : feed.id));
    }
  }
  // A layer without onInput lets events through.
  {
    Block tree = layer();
    Box tb = place(tree, {0, 720, 0, 480});
    assert(!press(tree, tb, 5, 5));
  }
}
