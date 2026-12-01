// A rounded instance is cut by the scissor alone: a clip on device-pixel
// edges keeps every pixel outside it clear, at 1x and 2x.

#include <glim/gpu/Device.h>
#include <glim/paint/Context.h>
#include <glim/paint/Renderer.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

int failures = 0;

constexpr glim::Vec2 kLogical{160, 120};
constexpr glim::Rect kClip{{30, 30}, {60, 60}};

bool painted(const std::vector<std::uint8_t>& px, int w, int x, int y) {
  return px[static_cast<std::size_t>((y * w + x) * 4)] > 128;
}

void expectEdge(const std::vector<std::uint8_t>& px, int w, int x, int y, bool want, int ratio) {
  if (painted(px, w, x, y) != want) {
    std::cerr << "FAIL: " << ratio << "x pixel " << x << "," << y << " should be "
              << (want ? "painted" : "clear") << '\n';
    ++failures;
  }
}

void check(glim::gpu::Device& device, int ratio) {
  glim::paint::Context ctx;
  ctx.setSize(kLogical);
  ctx.beginFrame();
  glim::paint::GroupParams clip;
  clip.clip = kClip;
  ctx.pushGroup(clip);
  ctx.setFillColor(0xff0000ff);
  ctx.fillRounded(glim::Rect{{10, 10}, {140, 100}}, glim::Radius{8.f});
  ctx.popGroup();
  ctx.finish();
  const int w = static_cast<int>(kLogical.x) * ratio;
  const int h = static_cast<int>(kLogical.y) * ratio;
  auto target = device.createFrameTarget({w, h});
  if (!target.ok()) {
    std::cerr << "frame target: " << target.message() << '\n';
    std::exit(EXIT_FAILURE);
  }
  glim::paint::Renderer renderer(device);
  renderer.drawToTarget(ctx.scene(), target.value());
  std::vector<std::uint8_t> px(static_cast<std::size_t>(w * h * 4));
  device.readPixels(target.value(), px.data(), px.size());
  const int x0 = static_cast<int>(kClip.origin.x) * ratio;
  const int y0 = static_cast<int>(kClip.origin.y) * ratio;
  const int x1 = static_cast<int>(kClip.origin.x + kClip.size.x) * ratio;
  const int y1 = static_cast<int>(kClip.origin.y + kClip.size.y) * ratio;
  const int mx = (x0 + x1) / 2;
  const int my = (y0 + y1) / 2;
  expectEdge(px, w, mx, y0 - 1, false, ratio);
  expectEdge(px, w, mx, y0, true, ratio);
  expectEdge(px, w, mx, y1 - 1, true, ratio);
  expectEdge(px, w, mx, y1, false, ratio);
  expectEdge(px, w, x0 - 1, my, false, ratio);
  expectEdge(px, w, x0, my, true, ratio);
  expectEdge(px, w, x1 - 1, my, true, ratio);
  expectEdge(px, w, x1, my, false, ratio);
}

}  // namespace

int main() {
  glim::gpu::DeviceCreateInfo info{};
#if defined(__APPLE__)
  info.backend = glim::gpu::Backend::Metal;
#else
  info.backend = glim::gpu::Backend::Vulkan;
#endif
  auto created = glim::gpu::Device::create(info);
  if (!created.ok()) {
    std::cerr << "headless GPU device failed: " << created.message() << '\n';
    return EXIT_FAILURE;
  }
  glim::gpu::Device device = std::move(created.value());
  check(device, 1);
  check(device, 2);
  if (failures == 0) {
    std::cout << "clip gpu ok\n";
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
