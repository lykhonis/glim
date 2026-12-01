#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <vector>

#include "glim/toolkit/Place.h"
#include "glim/toolkit/Toolkit.h"
#include "glim/toolkit/elements/Roll.h"

namespace glim {
namespace toolkit {

bool Screen::pointerDown(
  const Block& tree,
  const Box& box,
  float x,
  float y,
  int pointerId,
  const Engine& engine,
  bool shift
) {
  // Events borrow: the payload must outlive the dispatch.
  const PointerDown press{x, y, clock.now, shift, &engine};
  Event down = Event::borrow(press);
  caretSince = clock.now;
  menuAt.reset();
  if (dispatchPointer(tree, box, x, y, down, engine)) {
    // Capture only on a focusable hit; a handled non-focusable clears stale capture.
    int hit = focusAt(tree, box, x, y, engine);
    if (hit >= 0) {
      focus = hit;
      drag = hit;
      dragId = pointerId;
    } else {
      drag = -1;
    }
    focusVisible = false;
    held = Vec2{x, y};
    heldSince = clock.now;
    return true;
  }
  drag = -1;
  return false;
}

bool Screen::contextPress(
  const Block& tree, const Box& box, float x, float y, const Engine& engine
) {
  const std::optional<TextFocus> held = textFocus(tree, box, engine);
  const bool inSelection = held && [&] {
    const std::size_t at = FieldGeometry::offsetAt(held->field, held->edit, held->rules, x, engine);
    const TextRange r = held->edit.selection;
    return at >= r.start && at <= r.end() && x >= held->field.x &&
           x <= held->field.x + held->field.w;
  }();
  if (!inSelection) {
    if (!pointerDown(tree, box, x, y, 0, engine)) return false;
    pointerUp(tree, box, x, y, engine);
  }
  if (!textFocus(tree, box, engine)) return false;
  menuAt = Vec2{x, y};
  return true;
}

bool Screen::holdTick(const Block& tree, const Box& box, const Engine& engine) {
  constexpr float kHoldSeconds = 0.5f;
  if (!held || clock.now - heldSince < kHoldSeconds) return false;
  const Vec2 at = *held;
  held.reset();
  if (!text(tree, box, {.op = TextOp::SelectWord}, engine)) return false;
  menuAt = at;
  return true;
}

bool Screen::pointerUp(const Block& tree, const Box& box, float x, float y, const Engine& engine) {
  const PointerUp release{x, y, clock.now};
  Event up = Event::borrow(release);
  const int captured = drag;
  drag = -1;
  held.reset();
  // The node that took the press hears its release, wherever it lands.
  if (captured >= 0) {
    if (const std::optional<bool> r = dispatchCaptured(tree, box, captured, up, engine)) return *r;
  }
  return dispatchPointer(tree, box, x, y, up, engine);
}

bool Screen::pointerMove(
  const Block& tree,
  const Box& box,
  float x,
  float y,
  bool pressed,
  int pointerId,
  const Engine& engine
) {
  if (!pressed) return hover(hoversAt(tree, box, x, y, engine), engine);
  if (held && (std::abs(x - held->x) > kTextTapSlop || std::abs(y - held->y) > kTextTapSlop)) {
    held.reset();
  }
  PointerMove move{x, y, pressed, clock.now, &engine};
  Event moved = Event::borrow(move);
  if (drag >= 0) {
    // Second finger never hijacks the drag.
    if (pointerId != dragId) return false;
    // Routed (not consumed) keeps the drag; stale falls back to hit-test.
    if (dispatchCaptured(tree, box, drag, moved, engine).has_value()) return false;
    drag = -1;
  }
  return dispatchPointer(tree, box, x, y, moved, engine);
}

bool Screen::pointerLeave(const Engine& engine) { return hover({}, engine); }

bool Screen::hover(std::vector<HoverAt> now, const Engine& engine) {
  Store* store = engine.store ? &engine.store->get() : nullptr;
  bool ran = false;
  for (const HoverAt& was : hovered_) {
    const bool stays =
      std::any_of(now.begin(), now.end(), [&](const HoverAt& h) { return h.path == was.path; });
    if (stays) continue;
    detail::AutoHandle scope(store, was.path);
    was.fn(std::nullopt);
    ran = true;
  }
  for (const HoverAt& h : now) {
    detail::AutoHandle scope(store, h.path);
    h.fn(h.at);
    ran = true;
  }
  hovered_ = std::move(now);
  return ran;
}

bool Screen::wheel(
  const Block& tree, const Box& box, float x, float y, float dx, float dy, const Engine& engine
) {
  if (dx == 0 && dy == 0) return false;
  // A handler under the pointer (an embedded component) takes the wheel first.
  const Wheel turned{x, y, dx, dy};
  if (dispatchPointer(tree, box, x, y, Event::borrow(turned), engine)) return true;
  struct Candidate {
    std::optional<std::reference_wrapper<const Roll>> roll;
    Box box;
  };
  std::vector<Candidate> found;
  detail::PointStack points(x, y);
  walk(
    tree,
    box,
    engine,
    [&](const Block& n, const Box& bx, const Engine&) -> bool {
      points.enter(n, bx);
      const Roll* r = rollOf(n);
      const auto [px, py] = points.point();
      if (r && r->scrollOff && points.visible() && detail::boxContains(bx, px, py)) {
        found.push_back({std::cref(*r), bx});
      }
      return true;
    },
    [&](const Block&, const Box&, const Engine&) { points.exit(); }
  );
  // Innermost first; edge-clamped inner rolls chain outward.
  for (auto it = found.rbegin(); it != found.rend(); ++it) {
    const Roll& r = it->roll->get();
    const Box rb = it->box;
    // Strict axis match: vertical wheels bubble past a horizontal strip.
    const RollMetrics m = rollMetrics(r, rb, engine);
    const float delta = m.horizontal ? dx : dy;
    if (delta == 0.0f || m.maxOff <= 0.0f) continue;
    const float next = detail::clampF(m.offset + delta, 0.0f, m.maxOff);
    if (next != m.offset) {
      r.scrollTo(next);
      // Direct by default; the coast only arms when opted in.
      if (smoothScroll) armFling(r, m, next, delta);
      return true;
    }
  }
  return false;
}

bool Screen::key(const Block& tree, const Box& box, Key key, const Engine& engine) {
  if (key == Key::Cancel && menuAt) {
    menuAt.reset();
    return true;
  }
  const KeyDelivery d = deliverKey(tree, box, focus, key, engine);
  const bool moved = d.focus != focus;
  focus = d.focus;
  focusVisible = true;
  caretSince = clock.now;
  return moved || d.result != KeyResult::Pass;
}

bool Screen::text(
  const Block& tree, const Box& box, const TextChange& change, const Engine& engine
) {
  caretSince = clock.now;
  return deliverText(tree, box, focus, change, engine);
}

bool Screen::caretOn(bool reduceMotion) const {
  constexpr float kHalfPeriod = 0.5f;
  const float since = clock.now - caretSince;
  return reduceMotion || since < 0.0f || static_cast<int>(since / kHalfPeriod) % 2 == 0;
}

std::optional<TextFocus> Screen::textFocus(const Block& tree, const Box& box, const Engine& engine)
  const {
  if (focus < 0) return std::nullopt;
  return textFocusAt(tree, box, focus, engine);
}

namespace {

// Release-coast tuning: gesture gap (s), stream blend, velocity cap, fling floor.
constexpr float kWheelGap = 0.1f;
constexpr float kVelKeep = 0.65f;
constexpr float kVelMax = 5000.0f;
constexpr float kFlingMin = 60.0f;

}  // namespace

void Screen::armFling(const Roll& r, const RollMetrics& m, float offset, float delta) {
  const float now = clock.now;
  const float dt = lastWheelAt_ < 0.0f ? -1.0f : now - lastWheelAt_;
  lastWheelAt_ = now;
  // Lone events re-anchor and kill coast: only rapid streams can fling.
  if (dt < 0.0f || dt > kWheelGap) {
    flingVel_ = dt > 0.0f ? delta / dt : 0.0f;
    flinging_ = false;
    flingCell_ = State<float>{};
    return;
  }
  flingVel_ = kVelKeep * flingVel_ + (1.0f - kVelKeep) * (delta / dt);
  if (flingVel_ > kVelMax) flingVel_ = kVelMax;
  if (flingVel_ < -kVelMax) flingVel_ = -kVelMax;
  flingCell_ = r.scrollOff;
  fling_ = flingTo(offset, flingVel_, 0.0f, m.maxOff, now);
  flinging_ = fling_.to != offset && (flingVel_ > kFlingMin || flingVel_ < -kFlingMin);
  if (!flinging_) flingCell_ = State<float>{};
}

bool Screen::tick(const Block& tree, const Box& box, const Engine& engine) {
  // Opt-out settles a live coast at once: nothing strands moving().
  if (!smoothScroll) {
    flinging_ = false;
    flingCell_ = State<float>{};
    return false;
  }
  if (!flinging_) return false;
  bool moved = false;
  {
    const float now = clock.now;
    std::optional<std::reference_wrapper<const Roll>> found;
    Box fb{};
    walk(tree, box, engine, [&](const Block& n, const Box& bx) {
      if (!found) {
        if (const Roll* r = rollOf(n)) {
          if (r->scrollOff == flingCell_) {
            found = std::cref(*r);
            fb = bx;
          }
        }
      }
    });
    if (!found) {
      flinging_ = false;
      flingCell_ = State<float>{};
    } else {
      const RollMetrics m = rollMetrics(found->get(), fb, engine);
      const float next = detail::clampF(fling_.at(now), 0.0f, m.maxOff);
      if (fling_.done(now)) {
        flinging_ = false;
        flingCell_ = State<float>{};
      }
      if (next != m.offset) {
        found->get().scrollTo(next);
        moved = true;
      }
    }
  }
  return moved;
}

bool Screen::needsPaint(const Store& store) const { return dirty.check(store.revision()); }

void Screen::painted(std::uint64_t revision) { dirty.acknowledge(revision); }

}  // namespace toolkit
}  // namespace glim
