#include <glim/paint/TargetSlots.h>

#include <algorithm>
#include <bit>
#include <optional>

namespace glim::paint {

namespace {

constexpr int kMinStep = 32;
constexpr std::int64_t kMaxWaste = 2;

}  // namespace

int TargetSlots::bucket(int n) {
  n = std::max(1, n);
  const int step =
    std::max(kMinStep, static_cast<int>(std::bit_floor(static_cast<unsigned>(n))) / 4);
  return (n + step - 1) / step * step;
}

TargetSlots::Lease TargetSlots::acquire(int w, int h) {
  w = std::max(1, w);
  h = std::max(1, h);
  const int bw = bucket(w);
  const int bh = bucket(h);
  const std::int64_t most = kMaxWaste * bw * bh;
  std::optional<std::size_t> best;
  std::optional<std::size_t> empty;
  for (std::size_t i = 0; i < slots_.size(); ++i) {
    const Slot& s = slots_[i];
    if (s.empty()) {
      if (!empty) empty = i;
      continue;
    }
    const std::int64_t area = std::int64_t{s.w} * s.h;
    if (s.lastUsed == frame_ || s.w < w || s.h < h || area > most) continue;
    if (!best || area < std::int64_t{slots_[*best].w} * slots_[*best].h) best = i;
  }
  if (best) {
    slots_[*best].lastUsed = frame_;
    return {*best, false};
  }
  const std::size_t i = empty.value_or(slots_.size());
  if (i == slots_.size()) slots_.emplace_back();
  slots_[i] = {bw, bh, frame_};
  return {i, true};
}

std::vector<std::size_t> TargetSlots::nextFrame() {
  std::vector<std::size_t> freed;
  for (std::size_t i = 0; i < slots_.size(); ++i) {
    Slot& s = slots_[i];
    if (!s.empty() && frame_ - s.lastUsed >= kIdleFrames) {
      s = {};
      freed.push_back(i);
    }
  }
  ++frame_;
  return freed;
}

}  // namespace glim::paint
