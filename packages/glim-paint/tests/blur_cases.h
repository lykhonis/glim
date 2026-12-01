#pragma once

// Blurs every renderer must agree on: backdrop frost at each sigma tier
// over a high-contrast backdrop that reaches past every plate's edge.

#include <glim/paint/Context.h>

namespace blur_cases {

using glim::Rect;

constexpr glim::Vec2 kLogical{320, 120};
constexpr float kSigmas[4] = {4.f, 8.f, 16.f, 24.f};

enum class Scene { Frost };

inline void recordBackdrop(glim::paint::Context& ctx) {
  ctx.setFillColor(0x203048ff);
  ctx.fill(Rect::fromSize(kLogical));
  for (int x = 0; x < static_cast<int>(kLogical.x); x += 16) {
    ctx.setFillColor((x / 16) % 2 == 0 ? 0xd04030ff : 0x3050c0ff);
    ctx.fill(Rect{{static_cast<float>(x), 0.f}, {8.f, kLogical.y}});
  }
  ctx.setFillColor(0xf0f0f0ff);
  ctx.fill(Rect{{0.f, 52.f}, {kLogical.x, 10.f}});
  ctx.setFillColor(0x000000ff);
  ctx.fill(Rect{{0.f, 96.f}, {kLogical.x, 6.f}});
}

// One rounded frost plate per sigma tier.
inline void recordFrost(glim::paint::Context& ctx) {
  recordBackdrop(ctx);
  for (int i = 0; i < 4; ++i) {
    glim::paint::GroupParams frost;
    frost.backdropBlur = kSigmas[i];
    frost.bounds = Rect{{12.f + 78.f * static_cast<float>(i), 20.f}, {62.f, 80.f}};
    frost.clipRadius = glim::Radius{12.f};
    ctx.pushGroup(frost);
    ctx.popGroup();
  }
}

inline void record(glim::paint::Context& ctx, Scene scene) {
  switch (scene) {
    case Scene::Frost:
      recordFrost(ctx);
      break;
  }
}

}  // namespace blur_cases
