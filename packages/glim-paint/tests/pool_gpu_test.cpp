// The isolate target pool on a real device: an isolate's target is
// never one still in use (another isolate's, the frame's own), and
// targets nobody used for a while are freed. Draw reports a frame with
// no drawable.

#include <glim/gpu/Device.h>
#include <glim/paint/Context.h>
#include <glim/paint/Renderer.h>

#include <glim/paint/TargetSlots.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
}

constexpr int kW = 128;
constexpr int kH = 128;

// A red square isolate holding a green one of nearly its size, so both
// ask the pool for the same target size; `nested` false leaves only the
// red one.
void record(glim::paint::Context& ctx, bool nested) {
  ctx.setSize({kW, kH});
  ctx.beginFrame();
  ctx.setFillColor(0x0000ffffu);
  ctx.fill(glim::Rect{{0, 0}, {kW, kH}});
  glim::paint::GroupParams p;
  p.opacity = 0.99f;
  p.isolate = true;
  ctx.pushGroup(p);
  ctx.setFillColor(0xff0000ffu);
  ctx.fill(glim::Rect{{4, 4}, {120, 120}});
  if (nested) {
    ctx.pushGroup(p);
    ctx.setFillColor(0x00ff00ffu);
    ctx.fill(glim::Rect{{16, 16}, {100, 100}});
    ctx.popGroup();
  }
  ctx.popGroup();
  ctx.finish();
}

struct Rgb {
  int r, g, b;
};

Rgb at(const std::vector<std::uint8_t>& px, int x, int y) {
  const std::size_t i = static_cast<std::size_t>((y * kW + x) * 4);
  return {px[i], px[i + 1], px[i + 2]};
}

}  // namespace

int main() {
  glim::gpu::DeviceCreateInfo info{};
  info.backend = glim::gpu::kBuildBackend;
  auto created = glim::gpu::Device::create(info);
  if (!created.ok()) {
    std::cerr << "headless GPU device failed: " << created.message() << '\n';
    return EXIT_FAILURE;
  }
  glim::gpu::Device device = std::move(created.value());
  glim::paint::Renderer renderer(device);
  auto target = device.createFrameTarget({kW, kH});
  if (!target.ok()) return EXIT_FAILURE;
  std::vector<std::uint8_t> px(static_cast<std::size_t>(kW * kH * 4), 0);

  // No drawable (a headless device, a layer that timed out):
  // draw says nothing reached the screen.
  {
    glim::paint::Context none;
    record(none, false);
    expect(!renderer.draw(none.scene()), "draw without a drawable reports it");
  }

  // One isolate a frame, then a frame between (a window asks for its
  // drawable), then two nested ones of the same size.
  glim::paint::Context ctx;
  record(ctx, false);
  renderer.drawToTarget(ctx.scene(), target.value());
  (void)device.nextDrawable();
  record(ctx, true);
  renderer.drawToTarget(ctx.scene(), target.value());
  expect(renderer.stats().isolateCount == 2, "two isolates");
  device.readPixels(target.value(), px.data(), px.size());
  const Rgb outer = at(px, 8, 8);
  const Rgb inner = at(px, 64, 64);
  const Rgb ground = at(px, 1, 1);
  expect(ground.b > 200 && ground.r < 40, "the target keeps its blue ground");
  expect(outer.r > 200 && outer.g < 40, "the outer isolate keeps its red");
  expect(inner.g > 200 && inner.r < 40, "the inner one its green");

  // Idle: the pool's targets go once no frame used them long enough.
  const std::uint64_t held = renderer.stats().targetBytes;
  glim::paint::Context empty;
  empty.setSize({kW, kH});
  empty.beginFrame();
  empty.setFillColor(0x000000ffu);
  empty.fill(glim::Rect{{0, 0}, {kW, kH}});
  empty.finish();
  for (std::uint64_t i = 0; i <= glim::paint::TargetSlots::kIdleFrames; ++i) {
    renderer.drawToTarget(empty.scene(), target.value());
  }
  expect(held > 0 && renderer.stats().targetBytes < held, "idle targets freed");

  // Blur targets only grow: a frame frosting a big plate and a small one
  // keeps what a frame frosting the big one alone holds, rather than
  // replacing the blur targets for each plate.
  glim::paint::Context frost;
  const auto recordFrost = [&](bool small) {
    frost.setSize({kW, kH});
    frost.beginFrame();
    frost.setFillColor(0x0000ffffu);
    frost.fill(glim::Rect{{0, 0}, {kW, kH}});
    glim::paint::GroupParams big;
    big.backdropBlur = 8.f;
    big.bounds = glim::Rect{{8, 8}, {100, 100}};
    frost.pushGroup(big);
    frost.popGroup();
    if (small) {
      glim::paint::GroupParams little = big;
      little.bounds = glim::Rect{{100, 100}, {20, 20}};
      frost.pushGroup(little);
      frost.popGroup();
    }
    frost.finish();
  };
  recordFrost(true);
  renderer.drawToTarget(frost.scene(), target.value());
  const std::uint64_t both = renderer.stats().targetBytes;
  recordFrost(false);
  renderer.drawToTarget(frost.scene(), target.value());
  expect(renderer.stats().targetBytes == both, "a smaller blur keeps the blur targets");
  recordFrost(true);
  renderer.drawToTarget(frost.scene(), target.value());
  expect(renderer.stats().targetBytes == both, "blur targets hold steady across frames");

  std::cout << "pool_gpu_test: " << (failures ? "FAIL" : "ok") << '\n';
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
