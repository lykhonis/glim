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
