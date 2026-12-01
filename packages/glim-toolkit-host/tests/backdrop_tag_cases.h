#pragma once

// backdrop() from tag to pixels: a frost plate per sigma tier over
// stripes that reach past every plate's edge, in one frost run. The last
// plate is the app's milk recipe: the node's own translucent fill lands
// on the frost, and its label on top. Recorded at a logical size so one
// scene renders at 1x and 2x on the software and GPU renderers.

#include <glim/paint/Context.h>

#include <cstdint>

#include "glim/toolkit.h"
#include "glim/toolkit/host/Paint.h"

namespace backdrop_tag_cases {

using namespace glim::toolkit;

constexpr glim::Vec2 kLogical{320, 120};
constexpr int kRadius = 12;

// Vertical stripes with a light and a dark band across them.
struct Stripes {
  const char* kind() const { return "Stripes"; }
  Box place(Constraints c, const Engine&) const { return resolveSize(kLogical.x, kLogical.y, c); }
  void paint(const Box& b, AnySink& sink, const Engine&) const {
    sink.fill(b, 0x203048ffu);
    for (float x = 0; x < b.w; x += 16) sink.fill({b.x + x, b.y, 8, b.h}, 0xd04030ffu);
    sink.fill({b.x, b.y + 52, b.w, 10}, 0xf0f0f0ffu);
    sink.fill({b.x, b.y + 96, b.w, 6}, 0x000000ffu);
  }
};

// The plate's size; paints nothing, so plates stay in one run.
struct Plate {
  static constexpr float kW = 62.f;
  static constexpr float kH = 80.f;
  const char* kind() const { return "Plate"; }
  Box place(Constraints c, const Engine&) const { return resolveSize(kW, kH, c); }
};

// A translucent white fill on the frost and a dark label.
struct Milk {
  const char* kind() const { return "Milk"; }
  Box place(Constraints c, const Engine&) const { return resolveSize(Plate::kW, Plate::kH, c); }
  void paint(const Box& b, AnySink& sink, const Engine&) const {
    sink.fillRounded(b, kRadius, 0xffffff59u);
    sink.fill({b.x + 12, b.y + 34, b.w - 24, 12}, 0x202020ffu);
  }
};

// Records into a frame already begun at kLogical.
inline void record(glim::paint::Context& ctx) {
  const auto frost = [](float blur) { return backdrop({.blur = blur, .radius = kRadius}); };
  const Block tree = stack(
    Stripes{},
    row(
      pad(12, 20),
      gap(16),
      column(frost(4), Plate{}),
      column(frost(8), Plate{}),
      column(frost(16), Plate{}),
      column(frost(24), Milk{})
    )
  );
  host::LayerFeed feed;
  host::ContextSink sink{ctx};
  const FrostOrder order =
    paintTree(tree, place(tree, {0, kLogical.x, 0, kLogical.y}), Engine{}, sink, feed);
  GLIM_ASSERT(order == FrostOrder::Ok, describe(order));
}

}  // namespace backdrop_tag_cases
