#pragma once

#include <type_traits>
#include <utility>

#include "glim/toolkit/Action.h"

namespace glim {
namespace toolkit {

// Hears a pointer with no button down while it is over the node, and
// its leave. Every hover node on the hit path hears it, ancestors too,
// as CSS :hover; a covered node does not. The node takes part in hit
// testing for it, through the same transforms as taps and paint.
struct HoverTag {
  Hover fn;
};

inline HoverTag hover(Hover fn) { return {std::move(fn)}; }

template <>
struct is_tag<HoverTag> : std::true_type {};
template <>
struct is_slot_tag<HoverTag> : std::true_type {};

}  // namespace toolkit
}  // namespace glim
