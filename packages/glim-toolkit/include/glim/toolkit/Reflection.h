#pragma once

#include <utility>

#include "glim/toolkit/Block.h"
#include "glim/toolkit/Factories.h"
#include "glim/toolkit/Tags.h"

namespace glim {
namespace toolkit {

struct Reflected {
  Block content;
  // How far below the content the mirror fades out; 0 spans the content.
  float length = 0.f;
  // The mirror's alpha where it meets the content.
  float alpha = 0.35f;
};

// A mirror reflection is a composition (K89): the content drawn again,
// flipped about its bottom edge, fading out over length, and inert. The
// result lays out as the content; the mirror paints below it.
inline Block reflected(Reflected r) {
  Block mirror = r.content;
  return stack(
    std::move(r.content),
    column(
      transform({.scale = {1, -1}, .anchor = {0.5f, 1}}),
      fade({.edge = FadeEdge::Bottom, .length = r.length, .fromAlpha = r.alpha, .toAlpha = 0}),
      inert(),
      std::move(mirror)
    )
  );
}

}  // namespace toolkit
}  // namespace glim
