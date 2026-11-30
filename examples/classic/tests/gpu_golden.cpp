#include <string>

#include "GpuGolden.h"
#include "Stage.h"

// The desktop through the GPU backend against the CPU golden; with
// "mirror" after the golden, the window's image entering the shelf.
// Pinned 2026-11-30 on Metal at 88111 channels over delta 2 (mirror
// 80608), max delta 195: anti-aliased edges, the largest on the shelf's
// front corner and the magnified icon's fractional-pixel edge. Tighten
// only with a measured reason.
int main(int argc, char** argv) {
  const bool mirror = argc > 2 && std::string(argv[2]) == "mirror";
  return glim::examples::runGpuGolden(
    argc,
    argv,
    "examples/classic/golden/classic.png",
    {.maxOverDelta = 100000, .maxChannelDelta = 200},
    [mirror](glim::paint::Context& ctx, glim::Vec2) {
      glim::toolkit::Store store;
      if (mirror)
        glim::classic::stageWindowAbove(
          store, glim::classic::Shelf{}.depth / 2
        );
      else
        glim::classic::stageGolden(store);
      glim::toolkit::host::LayerFeed feed;
      glim::classic::paintClassicScene(ctx, feed, store);
    }
  );
}
