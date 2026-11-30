// The software renderer's clip scene against its PNG golden.
// Usage: glim-clip-golden <pixel ratio> <golden.png>

#include <glim/image/Golden.h>
#include <glim/image/Image.h>
#include <glim/paint/Software.h>

#include <cstdlib>
#include <iostream>
#include <string>

#include "clip_cases.h"

int main(int argc, char** argv) {
  if (argc != 3) {
    std::cerr << "usage: " << argv[0] << " <pixel ratio> <golden.png>\n";
    return EXIT_FAILURE;
  }
  const float ratio = std::stof(argv[1]);
  const int w = static_cast<int>(clip_cases::kLogical.x * ratio);
  const int h = static_cast<int>(clip_cases::kLogical.y * ratio);
  glim::paint::Context ctx;
  ctx.setSize(clip_cases::kLogical);
  ctx.beginFrame();
  clip_cases::record(ctx);
  ctx.finish();
  glim::image::Image got = glim::image::Image::rgba8(w, h);
  glim::paint::rasterScene(ctx.scene(), w, h, got.rgba.data());
  const std::string name = std::string("clip-") + argv[1] + "x";
  if (!glim::image::matchCpuGolden(got, argv[2], name.c_str(), name.c_str())) return EXIT_FAILURE;
  std::cout << name << " ok\n";
  return EXIT_SUCCESS;
}
