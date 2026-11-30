#include <cmath>
#include <optional>
#include <vector>

#include "test_helpers.h"

using namespace glim::toolkit;
using glim::Vec2;

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1e-2f; }

struct Sized {
  float w = 50;
  float h = 20;
  const char* kind() const { return "Sized"; }
  Box place(Constraints c, const Engine&) const { return detail::resolveSize(w, h, c); }
};

// Every point a hover handler heard, nullopt for a leave.
struct Heard {
  std::vector<std::optional<Vec2>> seen;
  Hover fn() {
    return [this](std::optional<Vec2> at) { seen.push_back(at); };
  }
  bool last(float x, float y) const {
    return !seen.empty() && seen.back() && near(seen.back()->x, x) && near(seen.back()->y, y);
  }
  bool left() const { return !seen.empty() && !seen.back(); }
};

Block sized(Heard& h, float w = 50, float hgt = 20) { return finish(Sized{w, hgt}, hover(h.fn())); }

// Counts the moves its handler receives, pressed or not.
struct Grab {
  int* moves;
  const char* kind() const { return "Grab"; }
  Box place(Constraints c, const Engine&) const { return detail::resolveSize(50.0f, 20.0f, c); }
  bool handleAt(const Box&, const Event& ev) const {
    if (ev.is<PointerDown>() || ev.is<PointerUp>()) return true;
    if (ev.is<PointerMove>()) {
      ++*moves;
      return true;
    }
    return false;
  }
};

bool move(Screen& s, const Block& tree, const Box& box, float x, float y) {
  return s.pointerMove(tree, box, x, y, false, 0);
}

}  // namespace

void test_hover() {
  // Enter, move and leave, in the node's own box under a translate.
  {
    Heard h;
    Block tree = column(translate(100, 50), sized(h));
    const Box tb = place(tree, {0, 720, 0, 480});
    Screen s;
    assert(!move(s, tree, tb, 10, 5));
    assert(h.seen.empty());
    assert(move(s, tree, tb, 110, 55));
    assert(h.seen.size() == 1 && h.last(10, 5));
    assert(move(s, tree, tb, 120, 60));
    assert(h.seen.size() == 2 && h.last(20, 10));
    assert(move(s, tree, tb, 300, 300));
    assert(h.seen.size() == 3 && h.left());
    assert(!move(s, tree, tb, 310, 300));
    assert(h.seen.size() == 3);
  }
  // Ancestors on the hit path hear it too, each in its own box; the pad
  // around a child still hovers its parent.
  {
    Heard outer, inner;
    Block tree = column(pad(10), translate(40, 0), hover(outer.fn()), sized(inner));
    const Box tb = place(tree, {0, 720, 0, 480});
    Screen s;
    assert(move(s, tree, tb, 40 + 10 + 5, 10 + 5));
    assert(inner.last(5, 5) && outer.last(55, 15));
    assert(move(s, tree, tb, 40 + 2, 2));
    assert(inner.left() && outer.last(42, 2));
    assert(move(s, tree, tb, 500, 400));
    assert(outer.left() && inner.seen.size() == 2);
  }
  // Only the topmost node's path: a covered sibling does not hover.
  {
    Heard below, above;
    Block tree = stack(sized(below), sized(above));
    const Box tb = place(tree, {0, 720, 0, 480});
    Screen s;
    assert(move(s, tree, tb, 5, 5));
    assert(above.last(5, 5) && below.seen.empty());
  }
  // Under a 3D tilt hover follows what paint drew, as taps do: the far
  // edge pulls in, the near edge grows past the flat box.
  {
    Heard h;
    const TransformTag tilt{.tilt = {0, 45}, .perspective = 400};
    Block tree = column(pad(100), transform(tilt), sized(h, 200, 100));
    const Box tb = place(tree, {0, 400, 0, 300});
    const Box pb{100, 100, 200, 100};
    Screen s;
    assert(move(s, tree, tb, pb.x + 100, pb.y + 50));
    assert(h.last(100, 50));
    assert(move(s, tree, tb, pb.x + pb.w - 4, pb.y + 50));
    assert(h.left());
    const glim::Vec3 c = glim::projectPlane(transformMatrix(tilt, pb), {pb.x + 4, pb.y + 4});
    assert(c.y / c.z < pb.y);
    assert(move(s, tree, tb, c.x / c.z, c.y / c.z));
    assert(h.last(4, 4));
  }
  // The pointer leaving the window leaves every hovered node, once.
  {
    Heard outer, inner;
    Block tree = column(hover(outer.fn()), sized(inner));
    const Box tb = place(tree, {0, 720, 0, 480});
    Screen s;
    assert(move(s, tree, tb, 5, 5));
    assert(s.pointerLeave());
    assert(outer.left() && inner.left());
    assert(!s.pointerLeave());
    assert(outer.seen.size() == 2 && inner.seen.size() == 2);
  }
  // A node gone from a rebuilt tree still hears its leave.
  {
    Heard h, other;
    Block tree = sized(h);
    Block next = finish(Sized{}, hover(other.fn()), inert());
    const Box tb = place(tree, {0, 720, 0, 480});
    Screen s;
    assert(move(s, tree, tb, 5, 5));
    assert(move(s, next, place(next, {0, 720, 0, 480}), 5, 5));
    assert(h.left() && other.seen.empty());
  }
  // Pressed drags route as before and never hover; hover moves never
  // reach pointer handlers.
  {
    Heard h;
    int moves = 0;
    Block tree = finish(Grab{&moves}, hover(h.fn()));
    const Box tb = place(tree, {0, 720, 0, 480});
    Screen s;
    assert(move(s, tree, tb, 5, 5));
    assert(moves == 0 && h.seen.size() == 1);
    assert(s.pointerDown(tree, tb, 5, 5, 1));
    s.pointerMove(tree, tb, 9, 9, true, 1);
    assert(moves == 1 && h.seen.size() == 1);
    s.pointerUp(tree, tb, 9, 9);
    assert(move(s, tree, tb, 9, 9));
    assert(h.last(9, 9) && moves == 1);
  }
}
