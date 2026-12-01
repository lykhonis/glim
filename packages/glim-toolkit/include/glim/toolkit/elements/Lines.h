#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "glim/toolkit/ConfigureFwd.h"
#include "glim/toolkit/Custom.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/Tags.h"
#include "glim/toolkit/Tokens.h"
#include "glim/toolkit/text/Text.h"
#include "glim/toolkit/theme/Keys.h"

namespace glim {
namespace toolkit {

struct Lines : WithAlign, WithSemantic, WithWrap, WithA11y {
  static constexpr const char* kKind = "Lines";
  const char* kind() const { return kKind; }
  A11yTraits a11yTraits() const { return {.role = A11yRole::Text}; }
  std::string text;
  Box place(Constraints c, const Engine& e) const {
    // Full wrap at maxW; overflow spills for Roll to re-flow.
    const text::Laid laid = text::layout(request({0, 0, c.maxW, kUnbounded}), wrap ? Engine{} : e);
    return resolveSize(laid.bounds.w, laid.bounds.h, c);
  }
  void record(const Box& box, Rec& rec, const Engine&) const {
    for (const auto& l : text::layout(request(box), Engine{}).lines) rec.push(kKind, l.box, l.text);
  }
  void paint(const Box& box, AnySink& sink, const Engine& e) const {
    const std::uint32_t ink = themeColor(e, kThemeInkOnLight);
    const float size = themeFloat(e, kThemeTypeLine, Tokens::kTypeLine);
    text::draw(text::layout(request(box), Engine{}), sink, ink, size);
  }

 private:
  // Breaks and aligns at the fixed advance, as Lines always has.
  text::Request request(const Box& box) const {
    return {.text = text, .box = box, .wrap = wrap, .align = align};
  }
};

template <class... As>
auto lines(std::string text, As&&... as) {
  Lines l;
  l.text = std::move(text);
  configureTags(l, std::forward<As>(as)...);
  return finish(std::move(l), std::forward<As>(as)...);
}

}  // namespace toolkit
}  // namespace glim
