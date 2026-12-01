#include <algorithm>
#include <cassert>
#include <cmath>
#include <random>

#include "glim/toolkit.h"

using namespace glim::toolkit;

namespace {

// The Slider element before it was composed from adjustable (96ef936),
// verbatim, as the reference its composition must match.
struct OldSlider {
  const char* kind() const { return "OldSlider"; }
  State<float> value;
  float lo = 0.0f;
  float hi = 1.0f;
  float step = 0.0f;
  float width = 200.0f;
  State<bool> held = {"slider-held", false};
  static float snap(float v, float lo, float hi, float step) {
    if (step > 0.0f) v = lo + std::round((v - lo) / step) * step;
    return std::clamp(v, std::min(lo, hi), std::max(lo, hi));
  }
  Box place(Constraints c, const Engine&) const { return resolveSize(width, Slider::kHeight, c); }
  float at(const Box& box, float x) const {
    const float track = std::max(1.0f, box.w - Slider::kKnob);
    const float t = std::clamp((x - box.x - Slider::kKnob / 2) / track, 0.0f, 1.0f);
    return snap(lo + t * (hi - lo), lo, hi, step);
  }
  float stepped(float v, int steps) const {
    const float by = step > 0.0f ? step : (hi - lo) / 10.0f;
    return snap(v + static_cast<float>(steps) * by, lo, hi, step);
  }
  bool handleAt(const Box& box, const Event& ev) const {
    const auto set = [&](float x) {
      const float next = at(box, x);
      if (next == *value) return false;
      value = next;
      return true;
    };
    if (auto d = ev.as<PointerDown>()) {
      held = true;
      set(d->get().x);
      return true;
    }
    if (auto m = ev.as<PointerMove>()) return m->get().pressed && *held && set(m->get().x);
    if (ev.is<PointerUp>()) {
      if (!*held) return false;
      held = false;
      return true;
    }
    return handle(ev);
  }
  bool handle(const Event& ev) const {
    int steps = 0;
    if (auto a = ev.as<Adjust>()) steps = a->get().step;
    if (auto k = ev.as<KeyPress>()) {
      if (k->get().key == Key::Right) steps = 1;
      if (k->get().key == Key::Left) steps = -1;
    }
    if (steps == 0) return false;
    const float next = stepped(*value, steps);
    if (next != *value) value = next;
    return true;
  }
  A11yTraits a11yTraits() const {
    return {.role = A11yRole::Slider, .actions = {A11yAction::Increment, A11yAction::Decrement}};
  }
};

// Random ranges, steps and input sequences give the old element and the
// composed slider the same values, and the same answers.
void sliderParity() {
  std::mt19937 rng(7);
  std::uniform_real_distribution<float> unit(0.0f, 1.0f);
  for (int round = 0; round < 200; ++round) {
    const float lo = std::round(unit(rng) * 200.0f - 100.0f);
    const float hi = lo + std::round(unit(rng) * 150.0f + 1.0f);
    const float steps[] = {0.0f, 1.0f, 0.5f, 5.0f, 0.1f};
    const float step = steps[rng() % 5];
    const float width = 60.0f + std::round(unit(rng) * 300.0f);
    Store store;
    Engine e;
    e.store = store;
    State<float> was = rootScope(e).state("was", lo);
    State<float> now = rootScope(e).state("now", lo);
    const auto oldTree = [&] { return column(Block{Custom{OldSlider{was, lo, hi, step, width}}}); };
    const auto newTree = [&] {
      return column(slider({.value = now, .lo = lo, .hi = hi, .step = step, .width = width}));
    };
    Block a = oldTree();
    Block b = newTree();
    const Box ab = e.place(a, {0, 500, 0, 100});
    const Box bb = e.place(b, {0, 500, 0, 100});
    Screen sa;
    Screen sb;
    sa.focus = 0;
    sb.focus = 0;
    bool held = false;
    for (int i = 0; i < 40; ++i) {
      const float x = unit(rng) * (width + 80.0f) - 40.0f;
      const float y = Slider::kHeight / 2;
      a = oldTree();
      b = newTree();
      bool ra = false;
      bool rb = false;
      switch (rng() % 5) {
        case 0:
          if (held) {
            ra = sa.pointerUp(a, ab, x, y, e);
            rb = sb.pointerUp(b, bb, x, y, e);
          } else {
            ra = sa.pointerDown(a, ab, x, y, 1, e);
            rb = sb.pointerDown(b, bb, x, y, 1, e);
          }
          held = !held;
          break;
        case 1:
        case 2:
          ra = sa.pointerMove(a, ab, x, y, held, 1, e);
          rb = sb.pointerMove(b, bb, x, y, held, 1, e);
          break;
        case 3: {
          const Key k = rng() % 2 ? Key::Left : Key::Right;
          ra = sa.key(a, ab, k, e);
          rb = sb.key(b, bb, k, e);
          break;
        }
        default: {
          const int n = static_cast<int>(rng() % 5) - 2;
          const float cx = ab.x + 10.0f;
          ra = dispatchPointer(a, ab, cx, y, Event::borrow(Adjust{n}), e);
          rb = dispatchPointer(b, bb, cx, y, Event::borrow(Adjust{n}), e);
          break;
        }
      }
      assert(*was == *now);
      assert(ra == rb);
    }
  }
}

}  // namespace

void test_slider() {
  Store store;
  Engine e;
  e.store = store;
  State<float> v = rootScope(e).state("tilt", 0.0f);
  const auto build = [&] {
    return column(pad(10), slider({.value = v, .lo = -45, .hi = 45, .step = 5, .width = 200}));
  };
  Block tree = build();
  Box tb = e.place(tree, {0, 400, 0, 100});
  const Box sb = focusBox(tree, tb, 0, e);
  assert(sb.w == 200 && sb.h > 0);
  const float cy = sb.y + sb.h / 2;

  // A press on the track jumps there, snapped to the step; a drag follows.
  Screen screen;
  screen.pointerDown(tree, tb, sb.x + sb.w * 0.75f, cy, 1, e);
  assert(*v == 20.0f || *v == 25.0f);
  tree = build();
  screen.pointerMove(tree, tb, sb.x + sb.w, cy, true, 1, e);
  assert(*v == 45.0f);
  tree = build();
  screen.pointerMove(tree, tb, sb.x - 50, cy, true, 1, e);
  assert(*v == -45.0f);
  tree = build();
  screen.pointerUp(tree, tb, sb.x - 50, cy, e);

  // Keys and screen readers step it, clamped to its range.
  const auto traits = [&] {
    tree = build();
    for (const A11yNode& n : a11yNodes(tree, tb, e)) {
      if (n.traits.role == A11yRole::Slider) return n.traits;
    }
    return A11yTraits{};
  };
  assert(traits().role == A11yRole::Slider);
  assert(traits().range && traits().range->now == -45.0f && traits().range->min == -45.0f);
  tree = build();
  assert(dispatchPointer(tree, tb, sb.x + 1, cy, Event::borrow(Adjust{1}), e));
  assert(*v == -40.0f);
  tree = build();
  assert(dispatchPointer(tree, tb, sb.x + 1, cy, Event::borrow(Adjust{-1}), e));
  tree = build();
  assert(dispatchPointer(tree, tb, sb.x + 1, cy, Event::borrow(Adjust{-1}), e));
  assert(*v == -45.0f);
  // Right steps up when focused.
  tree = build();
  screen.focus = 0;
  screen.key(tree, tb, Key::Right, e);
  assert(*v == -40.0f);

  // A drag pressed beside the slider that crosses it leaves it be.
  tree = build();
  Screen other;
  other.pointerDown(tree, tb, sb.x + sb.w + 50, cy, 1, e);
  tree = build();
  other.pointerMove(tree, tb, sb.x + sb.w * 0.5f, cy, true, 1, e);
  tree = build();
  other.pointerUp(tree, tb, sb.x + sb.w * 0.5f, cy, e);
  assert(*v == -40.0f);

  sliderParity();
}
