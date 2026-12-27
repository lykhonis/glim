#pragma once

// Block tree → sink emission on the canonical walk; sink-agnostic.
#include "glim/toolkit/Block.h"
#include "glim/toolkit/Focus.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/Tags.h"
#include "glim/toolkit/Tokens.h"
#include "glim/toolkit/Walk.h"
#include "glim/toolkit/elements/Seat.h"
#include "glim/toolkit/theme/Keys.h"

namespace glim {
namespace toolkit {

namespace detail {

FrostOrder emitTree(const Block& b, const Box& box, const Engine& e, AnySink& sink);

}  // namespace detail

// Paints the tree into sink. Returns why it left out a backdrop plate,
// if it did (BackdropTag); FrostOrder::Ok otherwise.
template <class S, class F>
FrostOrder paintTree(const Block& b, const Box& box, const Engine& e, S& sink, F& feed) {
  AnySink any = wrapSink(sink, feed);
  return detail::emitTree(b, box, e, any);
}

// Focus ring is a paint-time overlay: paint the tree first, then the ring last.
template <class S>
void paintFocusRing(
  const Block& root,
  const Box& box,
  int index,
  S& sink,
  const Engine& e = Engine{},
  bool visible = true
) {
  if (!visible) return;
  Box rb = focusRingBox(root, box, index, 2.0f, e);
  if (rb.w <= 0 || rb.h <= 0) return;
  sink.stroke(rb, 4, 2.0f, themeColor(e, kThemeFocusRing));
}

// Caret of the focused text field, drawn whether or not the ring shows.
template <class S>
void paintCaret(const Block& root, const Box& box, int index, S& sink, const Engine& e = Engine{}) {
  if (index < 0) return;
  if (auto f = textFocusAt(root, box, index, e))
    sink.fill(f->caret, themeColor(e, kThemeFocusRing));
}

}  // namespace toolkit
}  // namespace glim
