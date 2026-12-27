#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "glim/toolkit/ConfigureFwd.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/Tags.h"

namespace glim {
namespace toolkit {

struct Roll : WithGap, WithAxis, WithScrollOffset {
  static constexpr const char* kKindH = "Roll.h";
  static constexpr const char* kKindV = "Roll.v";
  static constexpr bool kClipsChildren = true;
  const char* kind() const { return axis == kAxisHorizontal ? kKindH : kKindV; }
  std::vector<Block> children;
  // Defaulted in Elements.cpp (Block is incomplete here).
  Roll();
  ~Roll();
  Roll(const Roll&);
  Roll& operator=(const Roll&);
  Roll(Roll&&);
  Roll& operator=(Roll&&);
  // Shared-handle write through a const view.
  void scrollTo(float v) const {
    if (scrollOff) scrollOff = v;
  }
  // Shrink-proofing: viewport/content can shrink under a live offset
  // (window resize, shorter content). Clamp on every layout so a
  // stale offset can never park the content past the end and show
  // void. Writes only when out of range, so steady frames are
  // untouched and the correction converges in one layout.
  void clampScroll(float maxOff) const {
    if (!scrollOff) return;
    const float o = *scrollOff;
    const float next = detail::clampF(o, 0.0f, maxOff > 0.0f ? maxOff : 0.0f);
    if (next != o) scrollTo(next);
  }
  Box place(Constraints c, const Engine& e) const;
  std::vector<Box> childBoxes(const Box& box, const Engine& e) const;
  Box childBox(std::size_t i, const Box& box, const Engine& e) const {
    return childBoxes(box, e)[i];
  }
};

// Finds rolls through slot-tag wrappers (expand wraps in
// Tagged/Custom, which get<Roll>() does not see through).
// Defined in Elements.cpp (Block is incomplete here).
const Roll* rollOf(const Block& n);

template <class... As>
auto roll(As&&... as) {
  Roll r;
  configure(r, r.children, std::forward<As>(as)...);
  return finish(std::move(r), std::forward<As>(as)...);
}

// Scroll geometry in one home so routing and scrollbar agree.
struct RollMetrics {
  float content = 0.0f;
  float viewport = 0.0f;
  float offset = 0.0f;
  float maxOff = 0.0f;
  bool horizontal = false;
};

RollMetrics rollMetrics(const Roll& r, const Box& box, const Engine& e);

}  // namespace toolkit
}  // namespace glim
