// Pills past a plate's cap are dropped, and the GPU renderer counts them
// in Stats instead of dropping them silently.

#include <glim/gpu/Device.h>
#include <glim/paint/Context.h>
#include <glim/paint/Renderer.h>

#include <cstdlib>
#include <iostream>

#include "cap_cases.h"

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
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
  auto target = device.createFrameTarget(
    {static_cast<int>(cap_cases::kLogical.x), static_cast<int>(cap_cases::kLogical.y)}
  );
  if (!target.ok()) {
    std::cerr << "frame target failed: " << target.message() << '\n';
    return EXIT_FAILURE;
  }

  glim::paint::Context lens;
  cap_cases::recordLens(lens);
  renderer.drawToTarget(lens.scene(), target.value());
  expect(renderer.stats().glassPillCount == glim::paint::kMaxLensPills, "a plate keeps the cap");
  expect(renderer.stats().droppedLensPills == 1, "the lens pill past the cap is counted");

  glim::paint::Context frost;
  cap_cases::recordBackdrop(frost);
  renderer.drawToTarget(frost.scene(), target.value());
  expect(renderer.stats().droppedBackdropPills == 1, "the backdrop pill past the cap is counted");
  expect(renderer.stats().droppedLensPills == 0, "a new frame starts the count again");

  device.destroyFrameTarget(target.value());
  std::cout << "caps_gpu_test: " << (failures ? "FAIL" : "ok") << '\n';
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
