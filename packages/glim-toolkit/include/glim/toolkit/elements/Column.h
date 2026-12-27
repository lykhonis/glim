#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "glim/toolkit/ConfigureFwd.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/Tags.h"

namespace glim {
namespace toolkit {

struct Column : WithGap, WithCenter, WithPad {
  static constexpr const char* kKind = "Column";
  const char* kind() const { return kKind; }
  std::vector<Block> children;
  // Defaulted in Elements.cpp (Block is incomplete here).
  Column();
  ~Column();
  Column(const Column&);
  Column& operator=(const Column&);
  Column(Column&&);
  Column& operator=(Column&&);
  Box place(Constraints c, const Engine& e) const;
  // All child boxes from one flow; walks take these instead of childBox per child.
  std::vector<Box> childBoxes(const Box& box, const Engine& e) const;
  Box childBox(std::size_t i, const Box& box, const Engine& e) const {
    return childBoxes(box, e)[i];
  }
};

template <class... As>
auto column(As&&... as) {
  Column c;
  configure(c, c.children, std::forward<As>(as)...);
  return finish(std::move(c), std::forward<As>(as)...);
}

}  // namespace toolkit
}  // namespace glim
