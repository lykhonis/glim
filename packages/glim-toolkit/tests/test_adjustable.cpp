#include <cassert>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "glim/toolkit.h"

using namespace glim::toolkit;
using glim::Vec2;

namespace {

// Content of a fixed size that paints nothing.
struct Sized {
  float w = 0;
  float h = 0;
  const char* kind() const { return "Sized"; }
  Box place(Constraints c, const Engine&) const { return resolveSize(w, h, c); }
};

Block sized(float w, float h) { return Block{Custom{Sized{w, h}}}; }

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

std::optional<A11yNode> nodeOfKind(
  const Block& tree, const Box& tb, const Engine& e, const std::string& kind
) {
  for (const A11yNode& n : a11yNodes(tree, tb, e)) {
    if (n.kind == kind) return n;
  }
  return std::nullopt;
}

}  // namespace

void test_adjustable() {
  // Press and drag go through the mapping, from the value at press; the
  // result lands on the grid inside lo..hi. Left and Right step, Adjust
  // steps and is handled even at a bound.
  {
    Store store;
    Engine e;
    e.store = store;
    State<float> v = rootScope(e).state("v", 3.0f);
    std::vector<float> froms;
    const auto build = [&] {
      return column(adjustable(
        sized(100, 20),
        {.value = v,
         .lo = 0,
         .hi = 10,
         .step = 2,
         .grid = 1,
         .drag =
           [&](const Drag& d, float from) {
             froms.push_back(from);
             return from + (d.at.x - d.down.x) / 10.0f;
           }}
      ));
    };
    Block tree = build();
    const Box tb = e.place(tree, {0, 400, 0, 100});
    Screen screen;
    screen.pointerDown(tree, tb, 10, 10, 1, e);
    assert(*v == 3.0f);
    tree = build();
    screen.pointerMove(tree, tb, 34, 10, true, 1, e);
    assert(*v == 5.0f);  // 3 + 2.4, on the grid
    tree = build();
    screen.pointerMove(tree, tb, 400, 10, true, 1, e);
    assert(*v == 10.0f);  // clamped
    tree = build();
    screen.pointerUp(tree, tb, 400, 10, e);
    assert(froms.size() == 4);
    for (float f : froms) assert(f == 3.0f);

    tree = build();
    const std::optional<A11yNode> n = nodeOfKind(tree, tb, e, "Adjustable");
    assert(n && n->traits.role == A11yRole::Slider);
    assert(n->traits.range && n->traits.range->now == 10.0f && n->traits.range->max == 10.0f);
    assert(n->traits.actions.has(A11yAction::Increment));
    assert(n->traits.actions.has(A11yAction::Decrement));
    assert(dispatchPointer(tree, tb, 50, 10, Event::borrow(Adjust{1}), e));  // at a bound
    assert(*v == 10.0f);
    tree = build();
    assert(dispatchPointer(tree, tb, 50, 10, Event::borrow(Adjust{-2}), e));
    assert(*v == 6.0f);
    tree = build();
    screen.focus = 0;
    screen.key(tree, tb, Key::Left, e);
    assert(*v == 4.0f);
    tree = build();
    screen.key(tree, tb, Key::Right, e);
    assert(*v == 6.0f);
    // Up and Down still move focus; the value stays.
    tree = build();
    screen.key(tree, tb, Key::Up, e);
    assert(*v == 6.0f);
  }

  // No step: a tenth of the range. No mapping: the pointer leaves it be.
  // The kind names the control in dumps.
  {
    Store store;
    Engine e;
    e.store = store;
    State<float> v = rootScope(e).state("v", 0.0f);
    const auto build = [&] {
      return column(adjustable(sized(100, 20), {.value = v, .lo = 0, .hi = 50, .kindName = "Dial"})
      );
    };
    Block tree = build();
    const Box tb = e.place(tree, {0, 400, 0, 100});
    assert(dispatchPointer(tree, tb, 50, 10, Event::borrow(Adjust{1}), e));
    assert(*v == 5.0f);
    Screen screen;
    tree = build();
    screen.pointerDown(tree, tb, 90, 10, 1, e);
    tree = build();
    screen.pointerUp(tree, tb, 90, 10, e);
    assert(*v == 5.0f);
    tree = build();
    assert(nodeOfKind(tree, tb, e, "Dial"));
  }

  // Paint and hit share one transform: a drag across the screen moves the
  // value along the node's own x, reversed under a flip, and a press
  // outside the turned box misses.
  {
    const auto dragged = [](TransformTag t, Vec2 from, Vec2 to) {
      Store store;
      Engine e;
      e.store = store;
      State<float> v = rootScope(e).state("v", 50.0f);
      const auto build = [&] {
        return column(
          pad(100),
          column(
            t,
            adjustable(
              sized(100, 20),
              {.value = v,
               .lo = 0,
               .hi = 100,
               .drag = [](const Drag& d, float f) { return f + (d.at.x - d.down.x); }}
            )
          )
        );
      };
      Block tree = build();
      const Box tb = e.place(tree, {0, 300, 0, 300});
      Screen screen;
      screen.pointerDown(tree, tb, from.x, from.y, 1, e);
      tree = build();
      screen.pointerMove(tree, tb, to.x, to.y, true, 1, e);
      tree = build();
      screen.pointerUp(tree, tb, to.x, to.y, e);
      return *v;
    };
    // Laid out at 100..200 x 100..120, centred on (150, 110).
    assert(near(dragged({}, {140, 110}, {160, 110}), 70.0f));
    assert(near(dragged({.scale = {-1, 1}}, {140, 110}, {160, 110}), 30.0f));
    // Turned a quarter clockwise, its x runs down the screen.
    assert(near(dragged({.rotate = 90}, {150, 100}, {150, 120}), 70.0f));
    assert(near(dragged({.rotate = 90}, {145, 110}, {155, 110}), 50.0f));
    // (110, 110) is inside the laid-out box but outside the turned one.
    assert(near(dragged({.rotate = 90}, {110, 110}, {110, 150}), 50.0f));
    // A drag pressed outside that enters the node leaves it be.
    assert(near(dragged({.rotate = 90}, {120, 110}, {150, 110}), 50.0f));
    assert(near(dragged({}, {50, 110}, {150, 110}), 50.0f));
  }

  // The drag pad reports the gesture in its own space: travel from the
  // press, the farthest distance so far, and the phase. A gesture, not a
  // value: the pad advertises no steps (it is focusable, so it activates).
  {
    Store store;
    Engine e;
    e.store = store;
    std::vector<Drag> seen;
    const auto build = [&](TransformTag t) {
      return column(
        pad(100), column(t, drag(sized(100, 20), [&](const Drag& d) { seen.push_back(d); }))
      );
    };
    const auto run = [&](TransformTag t, Vec2 a, Vec2 b) {
      seen.clear();
      Screen screen;
      Block tree = build(t);
      const Box tb = e.place(tree, {0, 300, 0, 300});
      screen.pointerDown(tree, tb, a.x, a.y, 1, e);
      screen.clock.now = 0.5f;
      tree = build(t);
      screen.pointerMove(tree, tb, b.x, b.y, true, 1, e);
      screen.clock.now = 1.0f;
      tree = build(t);
      screen.pointerMove(tree, tb, a.x, a.y, true, 1, e);
      tree = build(t);
      screen.pointerUp(tree, tb, a.x, a.y, e);
    };
    run(translate(10, 0), {130, 110}, {150, 110});
    assert(seen.size() == 4);
    assert(seen[0].phase == Drag::Phase::Down && seen[3].phase == Drag::Phase::Up);
    assert(near(seen[1].at.x - seen[1].down.x, 20.0f) && near(seen[1].travel, 20.0f));
    assert(near(seen[2].at.x - seen[2].down.x, 0.0f) && near(seen[2].travel, 20.0f));
    assert(near(seen[1].box.w, 100.0f));
    assert(near(seen[1].velocity.x, 40.0f) && near(seen[2].velocity.x, -40.0f));
    run(transform({.rotate = 90}), {150, 100}, {150, 120});
    assert(seen.size() == 4 && near(seen[1].at.x - seen[1].down.x, 20.0f));
    assert(near(seen[1].at.y - seen[1].down.y, 0.0f));

    // The release reaches the node that took the press, wherever it lands;
    // its gesture ends there, so a later drag entering from outside is
    // still not its own.
    {
      seen.clear();
      Screen screen;
      Block tree = build({});
      const Box tb = e.place(tree, {0, 300, 0, 300});
      screen.pointerDown(tree, tb, 150, 110, 1, e);
      tree = build({});
      screen.pointerMove(tree, tb, 150, 250, true, 1, e);
      tree = build({});
      screen.pointerUp(tree, tb, 150, 250, e);
      assert(seen.size() == 3 && seen[2].phase == Drag::Phase::Up);
      assert(near(seen[2].at.y, 250.0f));
      tree = build({});
      screen.pointerDown(tree, tb, 150, 250, 1, e);
      tree = build({});
      screen.pointerMove(tree, tb, 150, 110, true, 1, e);
      tree = build({});
      screen.pointerUp(tree, tb, 150, 110, e);
      assert(seen.size() == 3);
    }

    Block tree = build({});
    const Box tb = e.place(tree, {0, 300, 0, 300});
    const std::optional<A11yNode> pad = nodeOfKind(tree, tb, e, "Drag");
    assert(pad && !pad->traits.actions.has(A11yAction::Increment));
    assert(!pad->traits.actions.has(A11yAction::Decrement));
  }
}
