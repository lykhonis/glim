#include <glim/paint/TargetSlots.h>

#include <cstdlib>
#include <iostream>
#include <set>

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
}

using glim::paint::TargetSlots;

}  // namespace

int main() {
  expect(
    TargetSlots::bucket(1) == 32 && TargetSlots::bucket(100) == 128, "small sizes: 32 px steps"
  );
  expect(
    TargetSlots::bucket(300) == 320 && TargetSlots::bucket(513) == 640, "a quarter octave above"
  );
  expect(TargetSlots::bucket(2400) == 2560, "at most a quarter larger");

  {
    // Within a frame every lease is its own target.
    TargetSlots pool;
    std::set<std::size_t> seen;
    for (int i = 0; i < 4; ++i) seen.insert(pool.acquire(100, 100).index);
    expect(seen.size() == 4, "four same-size leases, four targets");
    pool.nextFrame();
    for (int i = 0; i < 4; ++i) expect(!pool.acquire(100, 100).fresh, "the next frame reuses them");
  }

  {
    // A hover sweep: a reflection and its mirror grow and shrink a few
    // px a frame across three passes, as the Dock bell does under a
    // pointer. Targets are made only where a size leaves what earlier
    // ones cover, and a shrinking isolate keeps its larger target.
    TargetSlots pool;
    int fresh = 0;
    const auto frame = [&](int t) {
      fresh += pool.acquire(300 + 4 * t, 90 + t).fresh ? 1 : 0;
      fresh += pool.acquire(600 + 6 * t, 60 + t / 2).fresh ? 1 : 0;
      pool.nextFrame();
    };
    for (int pass = 0; pass < 3; ++pass) {
      for (int t = 0; t <= 90; ++t) frame(pass % 2 == 0 ? t : 90 - t);
    }
    std::cout << "sweep: " << fresh << " targets made\n";
    expect(fresh <= 24, "a sweep makes few targets");

    // Idle: every target goes after kIdleFrames frames without use.
    std::size_t live = 0;
    for (const TargetSlots::Slot& s : pool.slots()) live += s.empty() ? 0 : 1;
    std::size_t freed = 0;
    for (std::uint64_t i = 0; i + 1 < TargetSlots::kIdleFrames; ++i)
      freed += pool.nextFrame().size();
    expect(live > 0 && freed < live, "held until idle long enough");
    freed += pool.nextFrame().size();
    expect(freed == live, "then all freed");
    expect(pool.acquire(64, 64).fresh, "and made again on use");
  }

  if (failures != 0) {
    std::cerr << failures << " failure(s)\n";
    return EXIT_FAILURE;
  }
  std::cout << "target_slots_test ok\n";
  return EXIT_SUCCESS;
}
