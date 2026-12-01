#pragma once

// A pad that follows a pressed pointer across its children: it takes
// their presses and drags, keeps the pointer's x while it is down
// inside, and hands the release point back. Its children keep focus
// and a11y. Display rules belong to whoever reads the pointer.

#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "glim/toolkit.h"

namespace glim::classic {

struct PointerPad {
  static constexpr const char* kKind = "PointerPad";
  const char* kind() const { return kKind; }
  float width = 0.0f;
  float height = 0.0f;
  toolkit::State<std::optional<float>> pointer;
  // Between the pad's own press and its release.
  toolkit::State<bool> held = {"pad-held", false};
  std::function<void(float x)> release;
  std::vector<toolkit::Block> children;

  toolkit::Box place(toolkit::Constraints c, const toolkit::Engine&)
    const {
    return toolkit::resolveSize(width, height, c);
  }
  toolkit::Box innerBox(const toolkit::Box& box) const { return box; }
  toolkit::Box childBox(
    std::size_t i, const toolkit::Box& box, const toolkit::Engine& e
  ) const {
    toolkit::Box b = e.place(children[i], {0, box.w, 0, box.h});
    b.x = box.x;
    b.y = box.y;
    return b;
  }
  void record(const toolkit::Box& box, toolkit::Rec& rec) const {
    rec.push(kKind, box);
  }
  bool handleAt(const toolkit::Box& box, const toolkit::Event& ev)
    const {
    if (auto d = ev.as<toolkit::PointerDown>()) {
      held = true;
      pointer = d->get().x;
      return true;
    }
    const auto inside = [&](float x, float y) {
      return x >= box.x && x < box.x + box.w && y >= box.y &&
             y < box.y + box.h;
    };
    if (auto m = ev.as<toolkit::PointerMove>()) {
      const toolkit::PointerMove& p = m->get();
      // Only the pad's own press scrubs, not a drag that entered it.
      if (!p.pressed || !*held) return false;
      // A drag that leaves lets go.
      pointer =
        inside(p.x, p.y) ? std::optional<float>(p.x) : std::nullopt;
      return true;
    }
    if (auto u = ev.as<toolkit::PointerUp>()) {
      if (!*held) return false;
      held = false;
      pointer = std::nullopt;
      // The release reaches the pad wherever it lands; only one on it
      // counts.
      if (release && inside(u->get().x, u->get().y))
        release(u->get().x);
      return true;
    }
    return false;
  }
  bool handle(const toolkit::Event&) const { return false; }
};

template <class... As>
toolkit::Block pointerPad(PointerPad p, As&&... as) {
  toolkit::configure(p, p.children, std::forward<As>(as)...);
  return toolkit::finish(std::move(p), std::forward<As>(as)...);
}

}  // namespace glim::classic
