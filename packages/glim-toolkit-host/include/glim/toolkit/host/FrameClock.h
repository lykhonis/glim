#pragma once

#include <algorithm>
#include <chrono>
#include <optional>

namespace glim {
namespace toolkit {
namespace host {

// The time motion samples: a frame stamped with when it is due on
// screen (the display link's target) moves to that stamp, so motion
// steps evenly with the display however late the main thread got to
// it; an unstamped tick moves to the wall clock. Never steps back.
class FrameClock {
 public:
  using Clock = std::chrono::steady_clock;

  explicit FrameClock(Clock::time_point start) : at_(start) {}

  // Seconds moved.
  float tick(Clock::time_point stamp, Clock::time_point wall) {
    const Clock::time_point to = std::max(at_, stamp != Clock::time_point{} ? stamp : wall);
    const float dt = std::chrono::duration<float>(to - at_).count();
    at_ = to;
    return dt;
  }

  Clock::time_point at() const { return at_; }

 private:
  Clock::time_point at_;
};

// Milliseconds between the loop's own ticks, on the wall clock. The
// first tick has none: its distance from startup is no frame interval.
class TickInterval {
 public:
  using Clock = std::chrono::steady_clock;

  float tick(Clock::time_point now) {
    const float ms = last_ ? std::chrono::duration<float, std::milli>(now - *last_).count() : 0.0f;
    last_ = now;
    return ms;
  }

 private:
  std::optional<Clock::time_point> last_;
};

}  // namespace host
}  // namespace toolkit
}  // namespace glim
