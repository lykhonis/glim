#pragma once

// clip() from tag to pixels: two panels whose content overflows their
// box on every side, cut flat and tilted, recorded at a logical size so
// one scene renders at 1x and 2x on the software and GPU renderers. The
// tilted panel cuts inside its 3D isolate, before the warp, so its cut
// is the box's trapezoid. A turned panel is left out: its cut is the
// documented gap (tags/Clip.h).

#include <glim/paint/Context.h>

#include <cstdint>

#include "glim/toolkit.h"
#include "glim/toolkit/host/Paint.h"

namespace clip_cases {

using namespace glim::toolkit;

constexpr glim::Vec2 kLogical{200, 120};

// Lays out as side x side and paints a checker reach px past its box.
struct Overflow {
  static constexpr float kSide = 70.f;
  static constexpr float kReach = 25.f;
  static constexpr float kCell = 12.f;
  const char* kind() const { return "Overflow"; }
  Box place(Constraints c, const Engine&) const { return detail::resolveSize(kSide, kSide, c); }
  void paint(const Box& b, AnySink& sink, const Engine&) const {
    const float x0 = b.x - kReach, y0 = b.y - kReach, side = kSide + kReach * 2;
    sink.fill({x0, y0, side, side}, 0x3a6ea5ffu);
    for (float y = 0; y < side; y += kCell)
      for (float x = static_cast<int>(y / kCell) % 2 ? kCell : 0; x < side; x += kCell * 2)
        sink.fill({x0 + x, y0 + y, kCell, kCell}, 0xf0c040ffu);
  }
};

inline Block panel(float x, const TransformTag& t) {
  return column(translate(x, 25), column(t, clip(), Overflow{}));
}

// Records into a frame already begun at kLogical.
inline void record(glim::paint::Context& ctx) {
  ctx.setFillColor(0x202428ffu);
  ctx.fill(glim::Rect::fromSize(kLogical));
  const Block tree =
    stack(panel(15, transform({})), panel(115, transform({.tilt = {50, 0}, .perspective = 160})));
  host::LayerFeed feed;
  host::ContextSink sink{ctx};
  paintTree(tree, place(tree, {0, kLogical.x, 0, kLogical.y}), Engine{}, sink, feed);
}

}  // namespace clip_cases
