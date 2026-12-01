#pragma once

#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "glim/toolkit/A11yTraits.h"
#include "glim/toolkit/Block.h"
#include "glim/toolkit/ConfigureFwd.h"
#include "glim/toolkit/Custom.h"
#include "glim/toolkit/Event.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/State.h"
#include "glim/toolkit/elements/Drag.h"
#include "glim/toolkit/tags/A11y.h"
#include "glim/toolkit/tags/Semantic.h"

namespace glim {
namespace toolkit {

namespace detail {
// v on the grid lo + k * grid (no grid: as is), inside lo..hi.
float snapValue(float v, float lo, float hi, float grid);
}  // namespace detail

// A value in lo..hi over its content: Left and Right and a screen reader's
// adjust step it, and a pointer drag sets it through `drag`. It is the a11y
// node (a slider with its range); its content paints.
struct Adjustable : WithSemantic, WithA11y {
  State<float> value;
  float lo = 0.0f;
  float hi = 1.0f;
  // Key and Adjust increment; 0 is a tenth of the range.
  float step = 0.0f;
  // Values land on lo + k * grid; 0 leaves them as they are.
  float grid = 0.0f;
  // The drag and the value at the press to the next value, or none to
  // leave it as it is. No mapping: the pointer leaves the value be.
  std::function<std::optional<float>(const Drag&, float from)> drag;
  // The control's kind in dumps and records.
  const char* kindName = "Adjustable";
  std::vector<Block> children;
  State<float> from = {"adjust-from", 0.0f};
  detail::DragTrack track;

  const char* kind() const { return kindName; }
  Box place(Constraints c, const Engine& e) const { return e.place(children[0], c); }
  void record(const Box& box, Rec& rec) const { rec.push(kindName, box); }
  Box innerBox(const Box& box) const { return box; }
  Box childBox(std::size_t, const Box& box, const Engine&) const { return box; }
  bool handleAt(const Box& box, const Event& ev) const;
  bool handle(const Event& ev) const;
  A11yTraits a11yTraits() const {
    return {
      .role = A11yRole::Slider,
      .range = A11yRange{*value, lo, hi},
      .actions = {A11yAction::Increment, A11yAction::Decrement},
    };
  }
  // value moved by `steps` increments, on the grid inside lo..hi.
  float stepped(float v, int steps) const;
};

template <class A, class... As>
auto adjustable(A&& content, Adjustable a, As&&... as) {
  a.children.push_back(toBlock(std::forward<A>(content)));
  configureTags(a, std::forward<As>(as)...);
  return finish(std::move(a), std::forward<As>(as)...);
}

}  // namespace toolkit
}  // namespace glim
