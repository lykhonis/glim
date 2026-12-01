#include "GpuGolden.h"
#include "glim/toolkit/host/Paint.h"

void paintInfotainmentScene(
  glim::paint::Context& ctx,
  glim::toolkit::host::LayerFeed& feed,
  glim::toolkit::Store& store,
  int focus,
  bool focusVisible
);

// The cluster through the GPU backend against the CPU golden. Pinned
// 2026-12-01 at 602089 channels over delta 2 on Metal and 639014 on
// Vulkan (lavapipe), max delta 154 on both: the map's glows and the
// glass frost, where the GPU and CPU blurs differ. Tighten only with a
// measured reason.
int main(int argc, char** argv) {
  return glim::examples::runGpuGolden(
    argc,
    argv,
    "examples/infotainment/golden/infotainment.png",
    {.maxOverDelta = 660000, .maxChannelDelta = 160},
    [](glim::paint::Context& ctx, glim::Vec2) {
      glim::toolkit::Store store;
      glim::toolkit::host::LayerFeed feed;
      paintInfotainmentScene(ctx, feed, store, -1, false);
    }
  );
}
