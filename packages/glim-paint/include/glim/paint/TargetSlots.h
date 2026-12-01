#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace glim::paint {

// Which pooled isolate target serves each request, and when one goes:
// the sizes and ages of the GPU pool's targets, without the GPU.
//
// Sizes round up to steps a quarter of their power of two (at least
// 32 px), so a target is at most a quarter larger than asked in each
// direction. A request takes the smallest free target that covers it
// and is at most twice its rounded area, so an isolate that grows or
// shrinks a little keeps its target instead of making a new one. A
// target no frame used for kIdleFrames frames is freed.
class TargetSlots {
 public:
  static constexpr std::uint64_t kIdleFrames = 60;

  struct Slot {
    int w = 0;
    int h = 0;
    std::uint64_t lastUsed = 0;
    bool empty() const { return w == 0; }
  };
  // `fresh`: the slot's target must be made at w x h first (freeing
  // any it held).
  struct Lease {
    std::size_t index = 0;
    bool fresh = false;
  };

  static int bucket(int n);

  // Distinct within a frame; slot indices never move.
  Lease acquire(int w, int h);
  // Ends a frame; returns the slots whose targets to free, now empty.
  std::vector<std::size_t> nextFrame();

  const std::vector<Slot>& slots() const { return slots_; }

 private:
  std::vector<Slot> slots_;
  std::uint64_t frame_ = 1;
};

}  // namespace glim::paint
