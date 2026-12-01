#pragma once

// Scenes that ask for one pill more than a plate can hold. Every renderer
// that collects pills reports the one it drops in Stats.

#include <glim/paint/Context.h>

namespace cap_cases {

using glim::Rect;

constexpr glim::Vec2 kLogical{400, 60};

// A glass plate made of kMaxLensPills + 1 rounded fills.
inline void recordLens(glim::paint::Context& ctx) {
  ctx.setSize(kLogical);
  ctx.beginFrame();
  ctx.setFillColor(0x204080ffu);
  ctx.fill(Rect::fromSize(kLogical));
  glim::paint::GroupParams plate;
  plate.lens = glim::paint::Lens{};
  plate.bounds = Rect{{0, 0}, kLogical};
  ctx.pushGroup(plate);
  ctx.setFillColor(0xffffff40u);
  for (int i = 0; i <= glim::paint::kMaxLensPills; ++i) {
    ctx.fillRounded(Rect{{4.f + 40.f * static_cast<float>(i), 10}, {32, 32}}, glim::Radius{8});
  }
  ctx.popGroup();
  ctx.finish();
}

// A frosted group made of kMaxBackdropPills + 1 rounded fills.
inline void recordBackdrop(glim::paint::Context& ctx) {
  ctx.setSize(kLogical);
  ctx.beginFrame();
  ctx.setFillColor(0x204080ffu);
  ctx.fill(Rect::fromSize(kLogical));
  glim::paint::GroupParams frost;
  frost.backdropBlur = 16.f;
  frost.bounds = Rect{{0, 0}, kLogical};
  ctx.pushGroup(frost);
  ctx.setFillColor(0xffffff40u);
  for (int i = 0; i <= glim::paint::kMaxBackdropPills; ++i) {
    ctx.fillRounded(Rect{{4.f + 40.f * static_cast<float>(i), 10}, {32, 32}}, glim::Radius{8});
  }
  ctx.popGroup();
  ctx.finish();
}

}  // namespace cap_cases
