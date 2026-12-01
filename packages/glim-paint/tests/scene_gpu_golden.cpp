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
  // Gradient rounded rects, pinned 2026-12-01 on Metal (over / maxDelta).
  // The GPU draws them as analytic instances. At 1x angles match exactly
  // (0 / 0; CPU strips painting corners twice measured 100 / 39); the
  // deltas are the tilt's resampling (isolated 989 / 85), and
  // a fractional clip edge, which the GPU rounds to whole pixels where the
  // CPU blends the partial one (clipped 375 / 118). At 2x the instance's
  // antialiased ramp is one logical pixel, like the solid rounded
  // instance's, where the CPU's is one device pixel, and strips (a line, a
  // rounded clip) sample per logical pixel (angles 48683 / 223, isolated
  // 4776 / 74, clipped 9238 / 158).
  if (scene == "gradient-angles") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 53000, .maxChannelDelta = 235}
              : glim::examples::GpuBand{.maxOverDelta = 100, .maxChannelDelta = 16};
  }
  if (scene == "gradient-isolated") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 5500, .maxChannelDelta = 90}
              : glim::examples::GpuBand{.maxOverDelta = 1200, .maxChannelDelta = 100};
  }
  if (scene == "gradient-clipped") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 10000, .maxChannelDelta = 170}
              : glim::examples::GpuBand{.maxOverDelta = 450, .maxChannelDelta = 130};
  }
  // Isolates under clips, pinned 2026-12-01 on Metal: the tilts resample
  // their edges and the shadow blurs differently (1x 3089 / 57, 2x 660 /
  // 57). An isolate spilling past its clip on the CPU measured 6235 / 223
  // and 11692 / 223.
  if (scene == "clip-nested") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 800, .maxChannelDelta = 64}
              : glim::examples::GpuBand{.maxOverDelta = 3400, .maxChannelDelta = 64};
  }
  // Disjoint nested clips, pinned 2026-12-01 on Metal: only whole-pixel
  // fills remain, so every renderer matches exactly. Drawing under the
  // empty clip measured 89724 / 223 (1x) and 363208 / 223 (2x).
  if (scene == "clip-empty") {
    return glim::examples::GpuBand{.maxOverDelta = 0, .maxChannelDelta = 0};
  }
  // Solid rounded rects with overrunning radii and under a rounded clip,
  // pinned 2026-12-01 on Metal. 1x matches exactly (0 / 0). At 2x the
  // instance's ramp is one logical pixel and the rounded clip's strips
  // sample per logical pixel (12102 / 148). Unclamped radii and an
  // ignored clip radius measured 8720 / 223 and 39918 / 223.
  if (scene == "clip-rounded") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 13000, .maxChannelDelta = 160}
              : glim::examples::GpuBand{.maxOverDelta = 0, .maxChannelDelta = 0};
  }
  // Blur tiers, pinned 2026-12-01 on Metal. Both renderers run one
  // Gaussian per sigma (BlurPlan.h), so content blur matches (1x 6 / 3, 2x
  // 20 / 4) and inside each frost plate pixels agree within 3 levels; the
  // rest is the plate's rounded edge, antialiased over 1.5 px on the CPU
  // and one fwidth on the GPU (1x 5478 / 123, 2x 7814 / 124). The GPU's
  // old fixed 5x5 frost tap measured 45784 / 125 and 200415 / 128, and its
  // old separable blur, stretched across bucketed targets, 68697 / 190 and
  // 285798 / 193 on content. Vulkan on lavapipe rounds its bilinear
  // weights coarser: frost 2x 10963 (CI) and 11115 (Mesa 26.3) / 124,
  // content 2x 2783 and 1687 / 4, the rest within Metal's bands.
  if (scene == "blur-frost") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 12000, .maxChannelDelta = 128}
              : glim::examples::GpuBand{.maxOverDelta = 5700, .maxChannelDelta = 128};
  }
  if (scene == "blur-content") {
    return hi ? glim::examples::GpuBand{.maxOverDelta = 3000, .maxChannelDelta = 8}
              : glim::examples::GpuBand{.maxOverDelta = 200, .maxChannelDelta = 8};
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
