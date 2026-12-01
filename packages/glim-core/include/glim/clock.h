#pragma once

#include <chrono>

namespace glim {

// A moment on another monotonic clock, in seconds (CACurrentMediaTime,
// display link and drawable timestamps), as a steady_clock time: its
// distance from that clock's `clockNow`, taken from `now`. The two
// clocks tick alike; only their epochs differ.
inline std::chrono::steady_clock::time_point steadyAt(
  double at, double clockNow, std::chrono::steady_clock::time_point now
) {
  return now + std::chrono::round<std::chrono::steady_clock::duration>(
                 std::chrono::duration<double>(at - clockNow)
               );
}

}  // namespace glim
