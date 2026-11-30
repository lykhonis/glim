// The software renderer's rotated-world scenes against their PNG goldens.
// Usage: glim-rotated-golden <shapes|gradients> <pixel ratio> <golden.png>

#include <glim/image/Golden.h>
#include <glim/image/Image.h>
#include <glim/paint/Software.h>

#include <cstdlib>
#include <iostream>
#include <string>

#include "rotated_cases.h"

int main(int argc, char** argv) {
  const std::optional<rotated_cases::Scene> scene =
    argc == 4 ? rotated_cases::sceneNamed(argv[1]) : std::nullopt;
  if (!scene) {
    std::cerr << "usage: " << argv[0] << " <shapes|gradients> <pixel ratio> <golden.png>\n";
    return EXIT_FAILURE;
  }
  const float ratio = std::stof(argv[2]);
  const int w = static_cast<int>(rotated_cases::kLogical.x * ratio);
  const int h = static_cast<int>(rotated_cases::kLogical.y * ratio);
  glim::paint::Context ctx;
  ctx.setSize(rotated_cases::kLogical);
  ctx.beginFrame();
  rotated_cases::record(ctx, *scene);
  ctx.finish();
  glim::image::Image got = glim::image::Image::rgba8(w, h);
  glim::paint::rasterScene(ctx.scene(), w, h, got.rgba.data());
  const std::string name = std::string("rotated-") + argv[1] + "-" + argv[2] + "x";
  if (!glim::image::matchCpuGolden(got, argv[3], name.c_str(), name.c_str())) return EXIT_FAILURE;
  std::cout << name << " ok\n";
  return EXIT_SUCCESS;
}
