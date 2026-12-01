#pragma once

// Clips every renderer must agree on. Clip edges sit on whole logical
// pixels: the GPU cuts with a scissor, which rounds a fractional edge.

#include <glim/paint/Context.h>

namespace clip_cases {

using glim::Rect;

constexpr glim::Vec2 kLogical{320, 120};

enum class Scene { Nested, Empty, Rounded };

inline glim::Mat4 tiltAbout(float cx, float cy, float radians) {
  return glim::Mat4::translate(cx, cy) * glim::Mat4::perspective(300) *
         glim::Mat4::rotateY(radians) * glim::Mat4::translate(-cx, -cy);
}

// Isolates nested in clips, each reaching past them: an opacity group
// and a tilt under a plain clip, and a shadowed group inside a clipped
// tilt. Only what the clips let show may land. Each clip holds a backing
// fill too, so merge keeps it on its own group.
inline void recordNested(glim::paint::Context& ctx) {
  glim::paint::GroupParams plain;
  plain.clip = Rect{{20, 20}, {80, 80}};
  ctx.pushGroup(plain);
  ctx.setFillColor(0x302060ff);
  ctx.fill(Rect{{30, 30}, {60, 60}});
  glim::paint::GroupParams faded;
  faded.opacity = 0.6f;
  ctx.pushGroup(faded);
  ctx.setFillColor(0xe0604aff);
  ctx.fill(Rect{{0, 40}, {120, 30}});
  ctx.popGroup();
  ctx.popGroup();

  glim::paint::GroupParams plainTilt;
  plainTilt.clip = Rect{{120, 20}, {80, 80}};
  ctx.pushGroup(plainTilt);
  ctx.setFillColor(0x302060ff);
  ctx.fill(Rect{{130, 30}, {60, 60}});
  glim::paint::GroupParams tilt;
  tilt.transform = tiltAbout(160, 60, 0.5f);
  ctx.pushGroup(tilt);
  ctx.setFillColor(0x58b8ffff);
  ctx.fill(Rect{{100, 45}, {120, 30}});
  ctx.popGroup();
  ctx.popGroup();

  glim::paint::GroupParams clippedTilt;
  clippedTilt.clip = Rect{{220, 20}, {80, 80}};
  clippedTilt.transform = tiltAbout(260, 60, 0.4f);
  ctx.pushGroup(clippedTilt);
  ctx.setFillColor(0x302060ff);
  ctx.fill(Rect{{220, 20}, {80, 80}});
  glim::paint::GroupParams inner;
  inner.shadow = glim::paint::ShadowBlur{.sigma = 4.f, .offset = {0, 6}};
  ctx.pushGroup(inner);
  ctx.setFillColor(0xffe060ff);
  ctx.fill(Rect{{200, 45}, {120, 30}});
  ctx.popGroup();
  ctx.popGroup();
}

// Disjoint nested clips leave nothing to show: every kind of content
// inside them, instanced, tessellated or isolated, draws nothing.
inline void recordEmpty(glim::paint::Context& ctx) {
  glim::paint::GroupParams outer;
  outer.clip = Rect{{20, 20}, {120, 80}};
  ctx.pushGroup(outer);
  ctx.setFillColor(0x302060ff);
  ctx.fill(Rect{{30, 30}, {100, 60}});
  glim::paint::GroupParams inner;
  inner.clip = Rect{{180, 20}, {120, 80}};
  ctx.pushGroup(inner);
  ctx.setFillColor(0xe0604aff);
  ctx.fillRounded(Rect{{10, 10}, {300, 100}}, glim::Radius{12.f});
  ctx.setFillColor(0x58b8ffff);
  ctx.fill(Rect{{10, 50}, {300, 20}});
  ctx.setFillColor(0xffe060ff);
  ctx.strokeRect(Rect{{16, 16}, {288, 88}}, glim::Radius{10.f}, 3.f);
  glim::paint::GroupParams faded;
  faded.opacity = 0.7f;
  ctx.pushGroup(faded);
  ctx.setFillColor(0x40c080ff);
  ctx.fill(Rect{{10, 30}, {300, 10}});
  ctx.popGroup();
  ctx.popGroup();
  ctx.popGroup();
}

// Solid rounded rects whose radii overrun their sides, filled and
// stroked, and one cut by a rounded clip.
inline void recordRounded(glim::paint::Context& ctx) {
  ctx.setFillColor(0xe0604aff);
  ctx.fillRounded(Rect{{20, 20}, {80, 30}}, glim::Radius{40.f});
  ctx.setFillColor(0x58b8ffff);
  ctx.fillRounded(Rect{{120, 15}, {50, 40}}, glim::Radius{30.f, 0.f, 30.f, 0.f});
  ctx.setFillColor(0xffe060ff);
  ctx.strokeRect(Rect{{24, 76}, {56, 28}}, glim::Radius{30.f}, 4.f);
  ctx.setFillColor(0x40c080ff);
  ctx.strokeRect(Rect{{110, 72}, {60, 36}}, glim::Radius{40.f, 4.f, 4.f, 40.f}, 3.f);

  glim::paint::GroupParams rounded;
  rounded.clip = Rect{{200, 20}, {100, 80}};
  rounded.clipRadius = glim::Radius{24.f};
  ctx.pushGroup(rounded);
  ctx.setFillColor(0x302060ff);
  ctx.fill(Rect{{190, 10}, {120, 100}});
  ctx.setFillColor(0xe0604aff);
  ctx.fillRounded(Rect{{190, 10}, {120, 50}}, glim::Radius{6.f});
  ctx.setFillColor(0xffe060ff);
  ctx.strokeRect(Rect{{196, 66}, {108, 40}}, glim::Radius{8.f}, 4.f);
  ctx.popGroup();
}

inline void record(glim::paint::Context& ctx, Scene scene) {
  ctx.setFillColor(0x202428ff);
  ctx.fill(Rect::fromSize(kLogical));
  if (scene == Scene::Nested) {
    recordNested(ctx);
  } else if (scene == Scene::Empty) {
    recordEmpty(ctx);
  } else {
    recordRounded(ctx);
  }
}

}  // namespace clip_cases
