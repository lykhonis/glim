#pragma once

#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "glim/math.h"
#include "glim/toolkit/Block.h"
#include "glim/toolkit/ConfigureFwd.h"
#include "glim/toolkit/Custom.h"
#include "glim/toolkit/Event.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/State.h"

namespace glim {
namespace toolkit {

// A pressed pointer's gesture on a node, in the node's own space: under a
// transform, `at`, `velocity` and `travel` follow the node's axes.
struct Drag {
  enum class Phase { Down, Move, Up };
  Phase phase = Phase::Down;
  Box box;              // the node's laid-out box
  Vec2 down;            // where the press went down
  Vec2 at;              // where the pointer is now
  Vec2 velocity;        // px/s, between the last two samples
  float travel = 0.0f;  // the farthest distance from `down` so far
  float time = 0.0f;
};

namespace detail {

// Turns the pointer events a node receives into Drag values. Its cells
// are keyed by the node's path, so each node tracks its own gesture.
struct DragTrack {
  State<Vec2> down = {"drag-down", Vec2{}};
  State<Vec2> last = {"drag-last", Vec2{}};
  State<float> lastTime = {"drag-last-time", 0.0f};
  State<Vec2> velocity = {"drag-velocity", Vec2{}};
  State<float> travel = {"drag-travel", 0.0f};
  // Between this node's press and its release.
  State<bool> pressed = {"drag-pressed", false};
  // The drag for this node's press, and its pressed moves and release
  // after it; none otherwise (a drag that entered from outside).
  std::optional<Drag> track(const Box& box, const Event& ev) const;
};

}  // namespace detail

// Reports a pressed pointer's gesture over its content. A gesture, not a
// value: it advertises no steps, and its content keeps its own a11y.
struct DragPad {
  static constexpr const char* kKind = "Drag";
  const char* kind() const { return kKind; }
  std::vector<Block> children;
  std::function<void(const Drag&)> onDrag;
  detail::DragTrack track;
  Box place(Constraints c, const Engine& e) const { return e.place(children[0], c); }
  void record(const Box& box, Rec& rec) const { rec.push(kKind, box); }
  Box innerBox(const Box& box) const { return box; }
  Box childBox(std::size_t, const Box& box, const Engine&) const { return box; }
  bool handleAt(const Box& box, const Event& ev) const {
    const std::optional<Drag> d = track.track(box, ev);
    if (!d) return false;
    if (onDrag) onDrag(*d);
    return true;
  }
  bool handle(const Event&) const { return false; }
};

template <class A, class... As>
auto drag(A&& content, std::function<void(const Drag&)> onDrag, As&&... as) {
  DragPad p;
  p.children.push_back(toBlock(std::forward<A>(content)));
  p.onDrag = std::move(onDrag);
  configureTags(p, std::forward<As>(as)...);
  return finish(std::move(p), std::forward<As>(as)...);
}

}  // namespace toolkit
}  // namespace glim
