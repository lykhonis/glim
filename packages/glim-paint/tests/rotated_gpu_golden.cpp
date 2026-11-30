// The GPU renderer's rotated-world scenes against the software goldens.
// Usage: <test> <golden.png> <shapes|gradients> <pixel ratio>

#include "GpuGolden.h"
#include "rotated_cases.h"

#include <cstdlib>
#include <iostream>
#include <string>

// Pinned 2026-11-30 on Metal. 1x matches exactly (0 / 0); its band
// leaves room for other backends' sampler and glyph filtering. At 2x the
// GPU samples rotated coverage per logical pixel and the CPU per device
// pixel (shapes 14079 / 119), and the gradient axis is read in world
// units, which differ between the two (gradients 125318 / 207): known-bug
// baselines that RP3 tightens.
namespace {

glim::examples::GpuBand bandFor(rotated_cases::Scene scene, float ratio) {
  if (scene == rotated_cases::Scene::Shapes) {
    return ratio > 1.f ? glim::examples::GpuBand{.maxOverDelta = 15500, .maxChannelDelta = 130}
                       : glim::examples::GpuBand{.maxOverDelta = 1500, .maxChannelDelta = 96};
  }
  return ratio > 1.f ? glim::examples::GpuBand{.maxOverDelta = 138000, .maxChannelDelta = 220}
                     : glim::examples::GpuBand{.maxOverDelta = 500, .maxChannelDelta = 16};
}

}  // namespace

int main(int argc, char** argv) {
  const std::optional<rotated_cases::Scene> scene =
    argc == 4 ? rotated_cases::sceneNamed(argv[2]) : std::nullopt;
  if (!scene) {
    std::cerr << "usage: " << argv[0] << " <golden.png> <shapes|gradients> <pixel ratio>\n";
    return EXIT_FAILURE;
  }
  const float ratio = std::stof(argv[3]);
  return glim::examples::runGpuGolden(
    argc,
    argv,
    argv[1],
    bandFor(*scene, ratio),
    [&](glim::paint::Context& ctx, glim::Vec2) { rotated_cases::record(ctx, *scene); },
    ratio
  );
}
