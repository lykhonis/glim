// The GPU renderer's clip scene against the software golden.
// Usage: <test> <golden.png> <pixel ratio>

#include <cstdlib>
#include <iostream>
#include <string>

#include "GpuGolden.h"
#include "clip_cases.h"

// Pinned 2026-11-30 on Metal. 2x matches exactly (0 / 0). At 1x both
// cut the same trapezoid; the software warp resamples the tilted isolate
// softer than the GPU (2360 / 144), all on the tilted panel.
int main(int argc, char** argv) {
  if (argc != 3) {
    std::cerr << "usage: " << argv[0] << " <golden.png> <pixel ratio>\n";
    return EXIT_FAILURE;
  }
  const float ratio = std::stof(argv[2]);
  return glim::examples::runGpuGolden(
    argc,
    argv,
    argv[1],
    ratio > 1.f ? glim::examples::GpuBand{.maxOverDelta = 200, .maxChannelDelta = 16}
                : glim::examples::GpuBand{.maxOverDelta = 2600, .maxChannelDelta = 150},
    [](glim::paint::Context& ctx, glim::Vec2) { clip_cases::record(ctx); },
    ratio
  );
}
