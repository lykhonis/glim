// The GPU renderer's tag scenes (tag_scenes.h) against the software goldens.
// Usage: <test> <golden.png> <scene> <pixel ratio>

#include <cstdlib>
#include <iostream>
#include <string_view>

#include "GpuGolden.h"
#include "tag_scenes.h"

namespace {

std::optional<glim::examples::GpuBand> bandFor(std::string_view scene, float ratio) {
  const bool hi = ratio > 1.f;
  // Pinned 2026-11-30 on Metal. 2x matches exactly (0 / 0). At 1x both
  // cut the same trapezoid; the software warp resamples the tilted isolate
  // softer than the GPU (2360 / 144), all on the tilted panel.
  if (scene == "clip") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 200, .maxChannelDelta = 16}
              : glim::examples::GpuBand{.maxOverDelta = 2600, .maxChannelDelta = 150};
  }
  // Pinned 2026-12-01 on Metal: the flat cards agree within a few levels
  // (1x 1 / 3, 2x 1887 / 6); the rest is the tilted card's warp, which
  // the software renderer resamples softer (1x 5710 / 9, 2x 40678 / 8).
  // A bridge that drops sigma measures 1x 62811 / 166, 2x 252253 / 170.
  // Vulkan on lavapipe: 1x 7134 (CI) and 7166 (Mesa 26.3) / 9, 2x 45074
  // and 44754 / 8.
  if (scene == "blur") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 49500, .maxChannelDelta = 12}
              : glim::examples::GpuBand{.maxOverDelta = 7900, .maxChannelDelta = 12};
  }
  // Pinned 2026-12-01 on Metal: inside every plate the renderers agree
  // within 1 level; the rest is the plates' rounded edges, antialiased
  // over 1.5 px on the CPU and one fwidth on the GPU (1x 5487 / 132, 2x
  // 8383 / 131), as in paint's blur-frost. Vulkan on lavapipe: 2x 11112
  // (CI) and 10886 (Mesa 26.3) / 131, 1x within Metal's band.
  if (scene == "backdrop") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 12200, .maxChannelDelta = 136}
              : glim::examples::GpuBand{.maxOverDelta = 5700, .maxChannelDelta = 136};
  }
  return std::nullopt;
}

}  // namespace

int main(int argc, char** argv) {
  const std::optional<tag_scenes::Scene> scene =
    argc == 4 ? tag_scenes::named(argv[2]) : std::nullopt;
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
