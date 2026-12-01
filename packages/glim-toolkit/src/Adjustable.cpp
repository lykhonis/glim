#include "glim/toolkit/elements/Adjustable.h"

#include <algorithm>
#include <cmath>

namespace glim {
namespace toolkit {

namespace detail {

float snapValue(float v, float lo, float hi, float grid) {
  if (grid > 0.0f) v = lo + std::round((v - lo) / grid) * grid;
  return std::clamp(v, std::min(lo, hi), std::max(lo, hi));
}

std::optional<Drag> DragTrack::track(const Box& box, const Event& ev) const {
  const auto sample = [&](Drag::Phase phase, Vec2 at, float time) {
    const float dt = time - *lastTime;
    if (phase != Drag::Phase::Down && dt > 0.0f) {
      velocity = Vec2{(at.x - last->x) / dt, (at.y - last->y) / dt};
    }
    const Vec2 from = *down;
    travel = std::max(*travel, std::hypot(at.x - from.x, at.y - from.y));
    last = at;
    lastTime = time;
    return Drag{
      .phase = phase,
      .box = box,
      .down = from,
      .at = at,
      .velocity = *velocity,
      .travel = *travel,
      .time = time,
    };
  };
  if (auto d = ev.as<PointerDown>()) {
    const Vec2 at{d->get().x, d->get().y};
    down = at;
    velocity = Vec2{};
    travel = 0.0f;
    pressed = true;
    return sample(Drag::Phase::Down, at, d->get().time);
  }
  if (auto m = ev.as<PointerMove>()) {
    if (!m->get().pressed || !*pressed) return std::nullopt;
    return sample(Drag::Phase::Move, {m->get().x, m->get().y}, m->get().time);
  }
  if (auto u = ev.as<PointerUp>()) {
    if (!*pressed) return std::nullopt;
    pressed = false;
    return sample(Drag::Phase::Up, {u->get().x, u->get().y}, u->get().time);
  }
  return std::nullopt;
}

}  // namespace detail

float Adjustable::stepped(float v, int steps) const {
  const float by = step > 0.0f ? step : (hi - lo) / 10.0f;
  return detail::snapValue(v + static_cast<float>(steps) * by, lo, hi, grid);
}

bool Adjustable::handleAt(const Box& box, const Event& ev) const {
  const std::optional<Drag> d = track.track(box, ev);
  if (!d) return handle(ev);
  if (d->phase == Drag::Phase::Down) from = *value;
  const std::optional<float> mapped = drag ? drag(*d, *from) : std::nullopt;
  if (!mapped) return d->phase != Drag::Phase::Move;
  const float next = detail::snapValue(*mapped, lo, hi, grid);
  if (next == *value) return d->phase != Drag::Phase::Move;
  value = next;
  return true;
}

bool Adjustable::handle(const Event& ev) const {
  int steps = 0;
  if (auto a = ev.as<Adjust>()) steps = a->get().step;
  if (auto k = ev.as<KeyPress>()) {
    if (k->get().key == Key::Right) steps = 1;
    if (k->get().key == Key::Left) steps = -1;
  }
  if (steps == 0) return false;
  const float next = stepped(*value, steps);
  if (next != *value) value = next;
  return true;
}

}  // namespace toolkit
}  // namespace glim
