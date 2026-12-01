#include <cstdint>
#include <vector>

#include "test_helpers.h"

using namespace glim::toolkit;

namespace {

Block key(const char* label) {
  return tap(lines(label), [] {}, pad(20));
}

float centerX(const A11yNode& n) { return n.box.x + n.box.w * 0.5f; }

// Focusable a11y frames by focus index: where each one is on screen.
std::vector<A11yNode> onScreen(const Block& tree, const Box& tb) {
  std::vector<A11yNode> out;
  for (const A11yNode& n : a11yNodes(tree, tb))
    if (n.focusable) out.push_back(n);
  return out;
}

// The focusable a hit at (x, y) lands on, by focus index; -1 when it lands
// on none.
int hitFocus(const Block& tree, const Box& tb, float x, float y) {
  const HitAt hit = hitWithBox(tree, tb, x, y);
  if (!hit.node) return -1;
  const std::vector<const Block*> all = focusables(tree, tb);
  for (std::size_t i = 0; i < all.size(); ++i)
    if (all[i] == &hit.node->get()) return static_cast<int>(i);
  return -1;
}

}  // namespace

void test_focus_moves() {
  // Arrow keys pick by where focusables are on screen, through the same
  // transforms paint, hit testing and a11y use, not by their layout boxes.

  // Two keys swapped by translate: the first in layout is the right one.
  {
    Block tree =
      row(gap(0), column(translate(100, 0), key("a")), column(translate(-100, 0), key("b")));
    Box tb = place(tree, {0, 720, 0, 480});
    const std::vector<A11yNode> seen = onScreen(tree, tb);
    assert(seen.size() == 2 && centerX(seen[0]) > centerX(seen[1]));
    assert(moveFocus(tree, tb, 0, FocusDir::Right) == 0);
    assert(moveFocus(tree, tb, 0, FocusDir::Left) == 1);
    assert(moveFocus(tree, tb, 1, FocusDir::Right) == 0);
  }
  // A row mirrored by scale -1 reads right to left.
  {
    Block tree = column(transform({.scale = {-1, 1}}), row(gap(0), key("a"), key("b"), key("c")));
    Box tb = place(tree, {0, 720, 0, 480});
    assert(moveFocus(tree, tb, 0, FocusDir::Right) == 0);
    assert(moveFocus(tree, tb, 0, FocusDir::Left) == 1);
    assert(moveFocus(tree, tb, 2, FocusDir::Right) == 1);
  }
  // Like classic's Dock: icons stacked at one layout origin and spread by
  // translate, under a shelf's tilt seen in perspective.
  {
    Block tree = column(
      pad(100),
      transform({.tilt = {64, 0}, .perspective = 420}),
      stack(
        column(translate(0, 0), key("a")),
        column(translate(80, 0), key("b")),
        column(translate(160, 0), key("c"))
      )
    );
    Box tb = place(tree, {0, 720, 0, 480});
    const std::vector<A11yNode> seen = onScreen(tree, tb);
    assert(seen.size() == 3);
    assert(centerX(seen[0]) < centerX(seen[1]) && centerX(seen[1]) < centerX(seen[2]));
    assert(moveFocus(tree, tb, 0, FocusDir::Right) == 1);
    assert(moveFocus(tree, tb, 1, FocusDir::Right) == 2);
    assert(moveFocus(tree, tb, 2, FocusDir::Left) == 1);
  }
  // A row tilted past edge-on about Y shows its back: right to left, in
  // perspective.
  {
    Block tree = column(
      pad(100),
      transform({.tilt = {0, 150}, .perspective = 400}),
      row(gap(0), key("a"), key("b"), key("c"))
    );
    Box tb = place(tree, {0, 720, 0, 480});
    const std::vector<A11yNode> seen = onScreen(tree, tb);
    assert(seen.size() == 3);
    assert(centerX(seen[0]) > centerX(seen[1]) && centerX(seen[1]) > centerX(seen[2]));
    assert(moveFocus(tree, tb, 0, FocusDir::Left) == 1);
    assert(moveFocus(tree, tb, 0, FocusDir::Right) == 0);
    assert(moveFocus(tree, tb, 2, FocusDir::Right) == 1);
  }
}

void test_focus_at() {
  // A press focuses what hit testing delivers it to: of two overlapping
  // focusables, the topmost, painted last.
  {
    Block tree = stack(key("under"), key("over"));
    Box tb = place(tree, {0, 720, 0, 480});
    const Box b = focusBox(tree, tb, 1);
    const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
    assert(hitFocus(tree, tb, x, y) == 1);
    assert(focusAt(tree, tb, x, y) == 1);
  }
  // Over a scene of overlapping, moved, turned, flipped and tilted
  // focusables, focusAt agrees with hit testing wherever the hit lands on
  // one.
  {
    Block tree = stack(
      key("a"),
      column(translate(30, 10), key("b")),
      column(transform({.rotate = 30}), row(gap(0), key("c"), key("d"))),
      column(transform({.scale = {-1, 1}}), key("e")),
      column(
        pad(20), transform({.tilt = {0, 50}, .perspective = 300}), row(gap(0), key("f"), key("g"))
      ),
      column(translate(-10, 40), key("h"))
    );
    Box tb = place(tree, {0, 720, 0, 480});
    std::uint32_t seed = 12345;
    const auto next = [&seed] {
      seed = seed * 1664525u + 1013904223u;
      return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24);
    };
    int landed = 0;
    for (int i = 0; i < 4000; ++i) {
      const float x = -20 + next() * 180, y = -20 + next() * 140;
      const int want = hitFocus(tree, tb, x, y);
      if (want < 0) continue;
      assert(focusAt(tree, tb, x, y) == want);
      ++landed;
    }
    assert(landed > 1000);
  }
}
