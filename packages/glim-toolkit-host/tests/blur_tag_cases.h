#pragma once

// blur() from tag to pixels: a card per sigma tier over stripes, the
// last one tilted, recorded at a logical size so one scene renders at 1x
// and 2x on the software and GPU renderers.

#include <glim/paint/Context.h>

#include <cstdint>

#include "glim/toolkit.h"
#include "glim/toolkit/host/Paint.h"

namespace blur_tag_cases {

using namespace glim::toolkit;

constexpr glim::Vec2 kLogical{320, 120};

// Vertical stripes over the whole box.
struct Stripes {
  const char* kind() const { return "Stripes"; }
  Box place(Constraints c, const Engine&) const { return resolveSize(kLogical.x, kLogical.y, c); }
  void paint(const Box& b, AnySink& sink, const Engine&) const {
    sink.fill(b, 0x203048ffu);
    for (float x = 0; x < b.w; x += 16) sink.fill({b.x + x, b.y, 8, b.h}, 0xd04030ffu);
  }
};

// A white card with a dark bar across it and a thin blue rule down it.
struct Card {
  static constexpr float kW = 34.f;
  static constexpr float kH = 60.f;
  const char* kind() const { return "Card"; }
  Box place(Constraints c, const Engine&) const { return resolveSize(kW, kH, c); }
  void paint(const Box& b, AnySink& sink, const Engine&) const {
    sink.fill(b, 0xf0f0f0ffu);
    sink.fill({b.x - 6, b.y + 22, kW + 12, 12}, 0x202020ffu);
    sink.fill({b.x + 16, b.y - 10, 2, kH + 20}, 0x58b8ffffu);
  }
};

inline Block card(float x, float sigma, const TransformTag& t) {
  return column(translate(x, 30), column(t, blur(sigma), Card{}));
}

// Records into a frame already begun at kLogical.
inline void record(glim::paint::Context& ctx) {
  const Block tree = stack(
    Stripes{},
    card(30, 4, transform({})),
    card(108, 8, transform({})),
    card(186, 16, transform({})),
    card(264, 24, transform({.tilt = {0, 40}, .perspective = 300}))
  );
  host::LayerFeed feed;
  host::ContextSink sink{ctx};
  paintTree(tree, place(tree, {0, kLogical.x, 0, kLogical.y}), Engine{}, sink, feed);
}

}  // namespace blur_tag_cases
