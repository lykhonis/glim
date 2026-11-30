#pragma once

#include <type_traits>

namespace glim {
namespace toolkit {

// Cuts a node's children to the node's own box, in the node's own space:
// inside its transform, so the cut turns and tilts with it. Paint and hit
// testing share the cut; a Roll clips the same way.
//
// Gaps, once: a11y frames are not cut (as a Roll's off-screen rows keep
// theirs). Under a 2D rotation or skew outside any 3D isolate, paint cuts
// to the screen-aligned bounds of the turned box while hit testing cuts
// to the box itself; under a tilt the cut is exact in both.
struct ClipTag {};
inline ClipTag clip() { return {}; }

template <>
struct is_tag<ClipTag> : std::true_type {};
template <>
struct is_slot_tag<ClipTag> : std::true_type {};

}  // namespace toolkit
}  // namespace glim
