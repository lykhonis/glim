#pragma once

// A head and what hangs from it: lays out as the head alone, and each
// further child hangs under the head's bottom-left corner, outside its
// box, at its own size. Children keep input, focus and a11y.

#include <cstddef>
#include <utility>
#include <vector>

#include "glim/toolkit.h"

namespace glim::classic {

struct Anchored {
  static constexpr const char* kKind = "Anchored";
  const char* kind() const { return kKind; }
  std::vector<toolkit::Block> children;

  toolkit::Box place(toolkit::Constraints c, const toolkit::Engine& e)
    const {
    return e.place(children.front(), c);
  }
  toolkit::Box innerBox(const toolkit::Box& box) const { return box; }
  toolkit::Box childBox(
    std::size_t i, const toolkit::Box& box, const toolkit::Engine& e
  ) const {
    if (i == 0) {
      toolkit::Box b = e.place(children[0], {0, box.w, 0, box.h});
      b.x = box.x;
      b.y = box.y;
      return b;
    }
    using toolkit::kUnbounded;
    toolkit::Box b =
      e.place(children[i], {0, kUnbounded, 0, kUnbounded});
    b.x = box.x;
    b.y = box.y + box.h;
    return b;
  }
  void record(const toolkit::Box& box, toolkit::Rec& rec) const {
    rec.push(kKind, box);
  }
};

template <class... As>
toolkit::Block anchored(Anchored a, As&&... as) {
  toolkit::configure(a, a.children, std::forward<As>(as)...);
  return toolkit::finish(std::move(a), std::forward<As>(as)...);
}

}  // namespace glim::classic
