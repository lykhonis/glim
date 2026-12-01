// The GPU renderer draws a gradient-filled rounded rect as one analytic
// instance, as it does a solid one, not as CPU coverage strips.

#include <glim/gpu/Device.h>
#include <glim/paint/Context.h>
#include <glim/paint/Renderer.h>

#include <cstdlib>
#include <functional>
#include <iostream>

namespace {

int failures = 0;

void expectEq(unsigned got, unsigned want, const char* what) {
  if (got != want) {
    std::cerr << "FAIL: " << what << ": got " << got << ", want " << want << '\n';
    ++failures;
  }
}

constexpr glim::paint::GradientStop kStops[3] = {
  {0.f, glim::Color{0xffe060ff}},
  {0.5f, glim::Color{0xe0604aff}},
  {1.f, glim::Color{0x302060ff}},
};

glim::paint::Matter ramp() {
  return glim::paint::Matter::linearGradient({20, 20}, {120, 80}, kStops, 3);
}

glim::paint::Stats draw(
  glim::gpu::Device& device, const std::function<void(glim::paint::Context&)>& record
) {
  glim::paint::Context ctx;
  ctx.setSize({160, 120});
  ctx.beginFrame();
  record(ctx);
  ctx.finish();
  auto target = device.createFrameTarget({160, 120});
  if (!target.ok()) {
    std::cerr << "frame target: " << target.message() << '\n';
    std::exit(EXIT_FAILURE);
  }
  glim::paint::Renderer renderer(device);
  renderer.drawToTarget(ctx.scene(), target.value());
  return renderer.stats();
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

  const glim::paint::Stats fill = draw(device, [](glim::paint::Context& ctx) {
    ctx.setFill(ramp());
    ctx.fillRounded(glim::Rect{{20.3f, 20.6f}, {100, 60}}, glim::Radius{18.f});
  });
  expectEq(fill.instances, 1, "a gradient rounded fill is one instance");
  expectEq(fill.draws, 1, "a gradient rounded fill is one draw");

  const glim::paint::Stats stroke = draw(device, [](glim::paint::Context& ctx) {
    ctx.setFill(ramp());
    ctx.strokeRect(glim::Rect{{20, 20}, {100, 60}}, glim::Radius{12.f}, 3.f);
  });
  expectEq(stroke.instances, 1, "a gradient rounded stroke is one instance");

  const glim::paint::Stats row = draw(device, [](glim::paint::Context& ctx) {
    ctx.setFill(ramp());
    for (int i = 0; i < 3; ++i) {
      ctx.fillRounded(glim::Rect{{10.f + 50.f * i, 30}, {40, 40}}, glim::Radius{20.f});
    }
  });
  expectEq(row.instances, 3, "three gradient rounded fills are three instances");
  expectEq(row.draws, 1, "consecutive gradient rounded fills share one draw");

  const glim::paint::Stats clipped = draw(device, [](glim::paint::Context& ctx) {
    glim::paint::GroupParams clip;
    clip.clip = glim::Rect{{30, 30}, {60, 40}};
    ctx.pushGroup(clip);
    ctx.setFill(ramp());
    ctx.fillRounded(glim::Rect{{20, 20}, {100, 60}}, glim::Radius{18.f});
    ctx.popGroup();
  });
  expectEq(clipped.instances, 1, "a pixel-aligned clip keeps the instance; the scissor cuts it");

  const glim::paint::Stats outside = draw(device, [](glim::paint::Context& ctx) {
    glim::paint::GroupParams clip;
    clip.clip = glim::Rect{{130, 90}, {20, 20}};
    ctx.pushGroup(clip);
    ctx.setFill(ramp());
    ctx.fillRounded(glim::Rect{{20, 20}, {60, 40}}, glim::Radius{18.f});
    ctx.popGroup();
  });
  expectEq(outside.instances, 0, "a shape outside its clip draws nothing");

  // Disjoint nested clips leave an empty clip, whose scissor is the whole target.
  const glim::paint::Stats empty = draw(device, [](glim::paint::Context& ctx) {
    glim::paint::GroupParams outer;
    outer.clip = glim::Rect{{0, 0}, {50, 50}};
    ctx.pushGroup(outer);
    glim::paint::GroupParams inner;
    inner.clip = glim::Rect{{80, 60}, {50, 50}};
    ctx.pushGroup(inner);
    ctx.setFill(ramp());
    ctx.fillRounded(glim::Rect{{20, 20}, {100, 60}}, glim::Radius{18.f});
    ctx.popGroup();
    ctx.popGroup();
  });
  expectEq(empty.instances, 0, "an empty clip draws nothing");

  if (failures == 0) {
    std::cout << "gradient gpu ok\n";
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
