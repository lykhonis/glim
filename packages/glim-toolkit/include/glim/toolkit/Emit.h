#pragma once

// Block tree → sink emission on the canonical walk; sink-agnostic.
#include <cstddef>
#include <cstdint>
#include <vector>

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

// Follows the emitter's visits, in order, to keep backdrop plates in one
// frost run before any glass (BackdropTag).
struct FrostRun {
  bool started = false;
  bool ended = false;
  bool glass = false;
  FrostOrder first = FrostOrder::Ok;

  // Whether n's backdrop plate may be drawn; notes the first that may not.
  bool visit(const Block& n) {
    bool draw = false;
    if (n.has<BackdropTag>()) {
      const FrostOrder o =
        glass ? FrostOrder::AfterGlass : (ended ? FrostOrder::SecondRun : FrostOrder::Ok);
      if (o == FrostOrder::Ok) {
        started = true;
        draw = true;
      } else if (first == FrostOrder::Ok) {
        first = o;
      }
    }
    const bool emits = paintsItself(n) || n.has<ShadowTag>() || n.has<BlurTag>() ||
                       n.has<GlassTag>() || n.has<TransformTag>() || n.has<FadeTag>() ||
                       clipsChildren(n);
    if (started && emits) ended = true;
    if (n.has<GlassTag>()) glass = true;
    return draw;
  }
};

template <class S, class F>
FrostOrder emitTree(const Block& b, const Box& box, const Engine& e, S& sink, F& feed) {
  std::vector<BlockRef> clips;
  std::vector<BlockRef> transforms;
  FrostRun frost;
  walk(
    b,
    box,
    e,
    [&](const Block& n, const Box& bx, const Engine& en) -> bool {
      // Frost goes under everything the node paints, its shadow included:
      // a leaf plate of what is already painted behind its box.
      if (frost.visit(n)) {
        const auto& f = n.tag<BackdropTag>()->get();
        sink.pushBackdrop(bx, f.radius, f.blur);
        sink.pop();
      }
      // Shadow wraps self + children: push before paintSelf so the
      // card fill itself lands in the shadow group.
      if (auto sh = n.tag<ShadowTag>()) {
        const auto& s = sh->get();
        sink.pushShadow(s.sigma, s.offsetX, s.offsetY, s.color, s.expandPx, s.opacity);
        transforms.push_back(std::cref(n));
      }
      // Blur wraps self + children too, inside the shadow, so the shadow
      // is cast by the blurred card.
      if (auto bl = n.tag<BlurTag>()) {
        sink.pushBlur(bl->get().sigma);
        transforms.push_back(std::cref(n));
      }
      paintSelf(n, bx, sink, feed, en);
      // Glass tags go on fill-only containers; text inside glass would frost.
      // Edge mask rides the group so flat plates skip the rim/hairline.
      if (auto g = n.tag<GlassTag>()) {
        sink.pushGlass(
          bx,
          g->get().radius,
          static_cast<std::uint8_t>(g->get().edge),
          g->get().tint,
          static_cast<std::uint8_t>(g->get().material),
          g->get().merge
        );
        sink.pop();
      }
      if (auto t = n.tag<TransformTag>()) {
        const Mat4 m = transformMatrix(t->get(), bx);
        if (!isIdentity(m)) {
          sink.pushTransform(m);
          transforms.push_back(std::cref(n));
        }
      }
      if (auto f = n.tag<FadeTag>()) {
        sink.pushFade(fadeIn(f->get(), bx));
        transforms.push_back(std::cref(n));
      }
      if (clipsChildren(n)) {
        sink.pushClip(bx);
        clips.push_back(std::cref(n));
      }
      return true;
    },
    [&](const Block& n, const Box&, const Engine&) {
      if (!clips.empty() && clips.back() && &clips.back()->get() == &n) {
        clips.pop_back();
        sink.pop();
      }
      // Drain every transform scope this node opened so none leaks
      // across siblings.
      while (!transforms.empty() && transforms.back() && &transforms.back()->get() == &n) {
        transforms.pop_back();
        sink.pop();
      }
    }
  );
  return frost.first;
}

}  // namespace detail

// Paints the tree into sink. Returns why it left out a backdrop plate,
// if it did (BackdropTag); FrostOrder::Ok otherwise.
template <class S, class F>
FrostOrder paintTree(const Block& b, const Box& box, const Engine& e, S& sink, F& feed) {
  return detail::emitTree(b, box, e, sink, feed);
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
