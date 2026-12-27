// Defaulted here: Block is incomplete in element headers and vector instantiates eagerly.
#include "glim/toolkit/Block.h"
#include "glim/toolkit/Tagged.h"
#include "glim/toolkit/Tags.h"

namespace glim {
namespace toolkit {

Row::Row() = default;
Row::~Row() = default;
Row::Row(const Row&) = default;
Row& Row::operator=(const Row&) = default;
Row::Row(Row&&) = default;
Row& Row::operator=(Row&&) = default;

Column::Column() = default;
Column::~Column() = default;
Column::Column(const Column&) = default;
Column& Column::operator=(const Column&) = default;
Column::Column(Column&&) = default;
Column& Column::operator=(Column&&) = default;

Stack::Stack() = default;
Stack::~Stack() = default;
Stack::Stack(const Stack&) = default;
Stack& Stack::operator=(const Stack&) = default;
Stack::Stack(Stack&&) = default;
Stack& Stack::operator=(Stack&&) = default;

Tap::Tap() = default;
Tap::~Tap() = default;
Tap::Tap(const Tap&) = default;
Tap& Tap::operator=(const Tap&) = default;
Tap::Tap(Tap&&) = default;
Tap& Tap::operator=(Tap&&) = default;

List::List() = default;
List::~List() = default;
List::List(const List&) = default;
List& List::operator=(const List&) = default;
List::List(List&&) = default;
List& List::operator=(List&&) = default;

Roll::Roll() = default;
Roll::~Roll() = default;
Roll::Roll(const Roll&) = default;
Roll& Roll::operator=(const Roll&) = default;
Roll::Roll(Roll&&) = default;
Roll& Roll::operator=(Roll&&) = default;

Box Row::place(Constraints c, const Engine& e) const {
  Constraints ic = detail::inset(c, static_cast<float>(2 * padH), static_cast<float>(2 * padV));
  detail::Flow f = detail::flowRow(children, gap, ic, e);
  if (centered) detail::centerRow(f);
  f.size.w = detail::clampF(f.size.w + static_cast<float>(2 * padH), c.minW, c.maxW);
  f.size.h = detail::clampF(f.size.h + static_cast<float>(2 * padV), c.minH, c.maxH);
  return f.size;
}

std::vector<Box> Row::childBoxes(const Box& box, const Engine& e) const {
  Box inner{
    box.x + static_cast<float>(padH),
    box.y + static_cast<float>(padV),
    box.w - static_cast<float>(2 * padH),
    box.h - static_cast<float>(2 * padV)
  };
  if (inner.w < 0) inner.w = 0;
  if (inner.h < 0) inner.h = 0;
  detail::Flow f = detail::flowRow(children, gap, {0, inner.w, 0, inner.h}, e);
  if (centered) detail::centerRow(f);
  return detail::offsetBoxes(std::move(f.children), inner.x, inner.y);
}

Box Column::place(Constraints c, const Engine& e) const {
  Constraints ic = detail::inset(c, static_cast<float>(2 * padH), static_cast<float>(2 * padV));
  detail::Flow f = detail::flowColumn(children, gap, ic, e);
  if (centered) detail::centerColumn(f);
  f.size.w = detail::clampF(f.size.w + static_cast<float>(2 * padH), c.minW, c.maxW);
  f.size.h = detail::clampF(f.size.h + static_cast<float>(2 * padV), c.minH, c.maxH);
  return f.size;
}

std::vector<Box> Column::childBoxes(const Box& box, const Engine& e) const {
  Box inner{
    box.x + static_cast<float>(padH),
    box.y + static_cast<float>(padV),
    box.w - static_cast<float>(2 * padH),
    box.h - static_cast<float>(2 * padV)
  };
  if (inner.w < 0) inner.w = 0;
  if (inner.h < 0) inner.h = 0;
  detail::Flow f = detail::flowColumn(children, gap, {0, inner.w, 0, inner.h}, e);
  if (centered) detail::centerColumn(f);
  return detail::offsetBoxes(std::move(f.children), inner.x, inner.y);
}

Box Roll::place(Constraints c, const Engine& e) const {
  if (axis == kAxisHorizontal) {
    Constraints content{0, kUnbounded, 0, c.maxH};
    detail::Flow f = detail::flowRow(children, gap, content, e);
    const float w = detail::clampF(f.size.w, c.minW, c.maxW);
    const float h = detail::clampF(f.size.h, c.minH, c.maxH);
    clampScroll(f.size.w - w);
    return {0, 0, w, h};
  }
  Constraints content{0, c.maxW, 0, kUnbounded};
  detail::Flow f = detail::flowColumn(children, gap, content, e);
  const float w = detail::clampF(f.size.w, c.minW, c.maxW);
  const float h = detail::clampF(f.size.h, c.minH, c.maxH);
  clampScroll(f.size.h - h);
  return {0, 0, w, h};
}

std::vector<Box> Roll::childBoxes(const Box& box, const Engine& e) const {
  float off = scrollOff ? *scrollOff : 0.0f;
  if (axis == kAxisHorizontal) {
    detail::Flow f = detail::flowRow(children, gap, {0, kUnbounded, 0, box.h}, e);
    return detail::offsetBoxes(std::move(f.children), box.x - off, box.y);
  }
  detail::Flow f = detail::flowColumn(children, gap, {0, box.w, 0, kUnbounded}, e);
  return detail::offsetBoxes(std::move(f.children), box.x, box.y - off);
}

RollMetrics rollMetrics(const Roll& r, const Box& box, const Engine& e) {
  RollMetrics m;
  m.horizontal = r.axis == kAxisHorizontal;
  m.offset = r.scrollOff ? *r.scrollOff : 0.0f;
  if (m.horizontal) {
    detail::Flow f = detail::flowRow(r.children, r.gap, {0, kUnbounded, 0, box.h}, e);
    m.content = f.size.w;
    m.viewport = box.w;
  } else {
    detail::Flow f = detail::flowColumn(r.children, r.gap, {0, box.w, 0, kUnbounded}, e);
    m.content = f.size.h;
    m.viewport = box.h;
  }
  m.maxOff = m.content - m.viewport;
  return m;
}

Box Tap::place(Constraints c, const Engine& e) const {
  Constraints ic = detail::inset(c, static_cast<float>(2 * padH), static_cast<float>(2 * padV));
  Box inner = e.place(children[0], ic);
  return resolveSize(
    inner.w + static_cast<float>(2 * padH), inner.h + static_cast<float>(2 * padV), c
  );
}

const Roll* rollOf(const Block& n) {
  if (auto r = n.get<Roll>()) return &r->get();
  // Slot tags wrap in Tagged/Custom; only ExpandTag can land on a roll.
  if (auto c = n.get<Custom>()) {
    if (auto t = c->get().as<Tagged<ExpandTag, Roll>>()) return &t->get().inner_;
  }
  return nullptr;
}

}  // namespace toolkit
}  // namespace glim
