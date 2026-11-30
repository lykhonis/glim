#include "GpuGolden.h"
#include "Stage.h"

// The desktop through the GPU backend against the CPU golden. Pinned
// 2026-11-30 on Metal at 101364 channels over delta 2, max delta 171
// (gel beads and glyph edges); tighten only with a measured reason.
int main(int argc, char** argv) {
  return glim::examples::runGpuGolden(
    argc,
    argv,
    "examples/classic/golden/classic.png",
    {.maxOverDelta = 110000, .maxChannelDelta = 180},
    [](glim::paint::Context& ctx, glim::Vec2) {
      glim::toolkit::Store store;
      glim::classic::stageGolden(store);
      glim::toolkit::host::LayerFeed feed;
      glim::classic::paintClassicScene(ctx, feed, store);
    }
  );
}
