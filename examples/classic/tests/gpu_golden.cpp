#include "GpuGolden.h"
#include "Stage.h"

// The desktop through the GPU backend against the CPU golden. Pinned
// 2026-11-30 on Metal at 89534 channels over delta 2, max delta 195:
// anti-aliased edges, the largest on the shelf's front corner and the
// magnified icon's fractional-pixel edge. Tighten only with a measured
// reason.
int main(int argc, char** argv) {
  return glim::examples::runGpuGolden(
    argc,
    argv,
    "examples/classic/golden/classic.png",
    {.maxOverDelta = 100000, .maxChannelDelta = 200},
    [](glim::paint::Context& ctx, glim::Vec2) {
      glim::toolkit::Store store;
      glim::classic::stageGolden(store);
      glim::toolkit::host::LayerFeed feed;
      glim::classic::paintClassicScene(ctx, feed, store);
    }
  );
}
