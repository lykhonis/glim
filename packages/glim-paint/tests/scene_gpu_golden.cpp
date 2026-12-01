// The GPU renderer's golden scenes (golden_scenes.h) against the software goldens.
// Usage: <test> <golden.png> <scene> <pixel ratio>

#include <cstdlib>
#include <iostream>
#include <string_view>

#include "GpuGolden.h"
#include "golden_scenes.h"

namespace {

// Rotated scenes, pinned 2026-11-30 on Metal. 1x matches exactly (0 / 0);
// its band leaves room for other backends' sampler and glyph filtering. At
// 2x the GPU samples rotated coverage per logical pixel and the CPU per
// device pixel (shapes 14079 / 119), and the gradient axis is read in world
// units, which differ between the two (gradients 125318 / 207): known-bug
// baselines that RP3 tightens.
std::optional<glim::examples::GpuBand> bandFor(std::string_view scene, float ratio) {
  const bool hi = ratio > 1.f;
  if (scene == "rotated-shapes") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 15500, .maxChannelDelta = 130}
              : glim::examples::GpuBand{.maxOverDelta = 1500, .maxChannelDelta = 96};
  }
  if (scene == "rotated-gradients") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 138000, .maxChannelDelta = 220}
              : glim::examples::GpuBand{.maxOverDelta = 500, .maxChannelDelta = 16};
  }
  return std::nullopt;
}

}  // namespace

int main(int argc, char** argv) {
  const std::optional<golden_scenes::Scene> scene =
    argc == 4 ? golden_scenes::named(argv[2]) : std::nullopt;
  const float ratio = argc == 4 ? std::stof(argv[3]) : 1.f;
  const std::optional<glim::examples::GpuBand> band =
    scene ? bandFor(argv[2], ratio) : std::nullopt;
  if (!scene || !band) {
    std::cerr << "usage: " << argv[0] << " <golden.png> <scene> <pixel ratio>\n";
    return EXIT_FAILURE;
  }
  return glim::examples::runGpuGolden(
    argc,
    argv,
    argv[1],
    *band,
    [&](glim::paint::Context& ctx, glim::Vec2) { scene->record(ctx); },
    ratio
  );
}
