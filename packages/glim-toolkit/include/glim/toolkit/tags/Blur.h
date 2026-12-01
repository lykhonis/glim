#pragma once

#include <type_traits>

namespace glim {
namespace toolkit {

// Blurs the node's own paint and its children's (CSS filter: blur). Paint
// draws them into one isolate, blurs it, and composites it where the
// node's enclosing transform puts it.
//
// sigma is in shadow()'s number space: logical px, snapped to the tiers
// 0, 4, 8, 16 and 24 (the Gaussian's own sigma is half the tier). Values
// between tiers land on one, so a tween would hop, not glide: blur does
// not animate. Pointer, focus and a11y ignore it.
//
// A native view (seat()) under blur trips paint's K50 assert: an isolate
// cannot hold the hole a native view shows through.
struct BlurTag {
  float sigma = 0.f;
};

inline BlurTag blur(float sigma) { return {sigma}; }

template <>
struct is_tag<BlurTag> : std::true_type {};

template <>
struct is_slot_tag<BlurTag> : std::true_type {};

}  // namespace toolkit
}  // namespace glim
