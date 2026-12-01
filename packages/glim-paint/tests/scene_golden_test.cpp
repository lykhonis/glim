// The software renderer's golden scenes (golden_scenes.h) against their PNGs.
// Usage: glim-scene-golden <scene> <pixel ratio> <golden.png>

#include <glim/image/Golden.h>
#include <glim/image/Image.h>
#include <glim/paint/Software.h>

#include <cstdlib>
#include <iostream>
#include <string>

#include "golden_scenes.h"

int main(int argc, char** argv) {
  const std::optional<golden_scenes::Scene> scene =
    argc == 4 ? golden_scenes::named(argv[1]) : std::nullopt;
  if (!scene) {
    std::cerr << "usage: " << argv[0] << " <scene> <pixel ratio> <golden.png>\n";
    return EXIT_FAILURE;
  }
  const float ratio = std::stof(argv[2]);
  const int w = static_cast<int>(scene->logical.x * ratio);
  const int h = static_cast<int>(scene->logical.y * ratio);
  glim::paint::Context ctx;
  ctx.setSize(scene->logical);
  ctx.beginFrame();
  scene->record(ctx);
  ctx.finish();
  glim::image::Image got = glim::image::Image::rgba8(w, h);
  glim::paint::rasterScene(ctx.scene(), w, h, got.rgba.data());
  const std::string name = std::string(argv[1]) + "-" + argv[2] + "x";
  if (!glim::image::matchCpuGolden(got, argv[3], name.c_str(), name.c_str())) return EXIT_FAILURE;
  std::cout << name << " ok\n";
  return EXIT_SUCCESS;
}
