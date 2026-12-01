#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include "glim/toolkit/Event.h"

namespace glim {
namespace toolkit {

using OnKey = std::function<KeyResult(const KeyPress&)>;

// Hears the keys that reach the node: the focused node's own, then each
// ancestor's up to the root, nearest first, until one returns Consumed.
// With nothing focused only the root's hears them. Activate is its own
// event and never comes here.
struct KeyTag {
  OnKey fn;
};

inline KeyTag onKey(OnKey fn) { return {std::move(fn)}; }

template <>
struct is_tag<KeyTag> : std::true_type {};
template <>
struct is_slot_tag<KeyTag> : std::true_type {};

}  // namespace toolkit
}  // namespace glim
