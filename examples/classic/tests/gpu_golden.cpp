#include <string>

#include "GpuGolden.h"
#include "Stage.h"

// The desktop through the GPU backend against the CPU golden; with
// "mirror" after the golden, the window's image entering the shelf, and
// with "menu", the File menu open.
// Pinned 2026-11-30 on Metal at 88111 channels over delta 2 (mirror
// 80608), max delta 195: anti-aliased edges, the largest on the shelf's
// front corner and the magnified icon's fractional-pixel edge. With the
// frosted menu bar (2026-12-01): Metal 39631 (mirror 35307, menu
// 40029), max delta 189; lavapipe within the band. Tighten only with a
// measured reason.
int main(int argc, char** argv) {
  const std::string scene = argc > 2 ? argv[2] : "";
  return glim::examples::runGpuGolden(
    argc,
    argv,
    "examples/classic/golden/classic.png",
    {.maxOverDelta = 100000, .maxChannelDelta = 200},
    [scene](glim::paint::Context& ctx, glim::Vec2) {
      glim::toolkit::Store store;
      if (scene == "mirror")
        glim::classic::stageWindowAbove(
          store, glim::classic::Shelf{}.depth / 2
        );
      else if (scene == "menu")
        glim::classic::stageMenu(store);
      else
        glim::classic::stageGolden(store);
      glim::toolkit::host::LayerFeed feed;
      glim::classic::paintClassicScene(ctx, feed, store);
    }
  );
}
