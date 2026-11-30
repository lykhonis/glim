#pragma once

#include <functional>
#include <optional>

#include "glim/math.h"

namespace glim {
namespace toolkit {

using Action = std::function<void()>;
// The pointer in the hovered node's box (origin at its top-left), or
// nullopt once it leaves.
using Hover = std::function<void(std::optional<Vec2>)>;

namespace detail {

inline bool invokeAction(const Action& a) {
  if (a) {
    a();
    return true;
  }
  return false;
}

}  // namespace detail

}  // namespace toolkit
}  // namespace glim
