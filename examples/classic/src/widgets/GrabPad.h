#pragma once

// A pad that reports how far a pressed pointer has travelled from
// where it went down on the pad, in the pad's own space. Whoever moves
// the pad by that travel keeps the grab point under the pointer.

#include <functional>
#include <utility>

#include "glim/toolkit.h"

namespace glim::classic {

struct GrabPad {
  static constexpr const char* kKind = "GrabPad";
  const char* kind() const { return kKind; }
  float width = 0.0f;
  float height = 0.0f;
  toolkit::State<Vec2> grab;
  std::function<void(Vec2 travel)> travel;

  toolkit::Box place(toolkit::Constraints c, const toolkit::Engine&)
    const {
    return toolkit::detail::resolveSize(width, height, c);
  }
  void record(const toolkit::Box& box, toolkit::Rec& rec) const {
    rec.push(kKind, box);
  }
  bool handleAt(const toolkit::Box&, const toolkit::Event& ev) const {
    if (auto d = ev.as<toolkit::PointerDown>()) {
      grab = Vec2{d->get().x, d->get().y};
      return true;
    }
    if (auto m = ev.as<toolkit::PointerMove>()) {
      if (!m->get().pressed) return false;
      if (travel) travel({m->get().x - grab->x, m->get().y - grab->y});
      return true;
    }
    return ev.is<toolkit::PointerUp>();
  }
};

template <class... As>
toolkit::Block grabPad(GrabPad p, As&&... as) {
  toolkit::configureTags(p, std::forward<As>(as)...);
  return toolkit::finish(std::move(p), std::forward<As>(as)...);
}

}  // namespace glim::classic
