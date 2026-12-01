#pragma once

// Gradient-filled rounded rects every renderer must agree on: linear
// gradients at CSS angles with 2, 3 and 8 stops, a stroke, a radial fill
// and a plain rect; then the same shapes under a rotated world, inside
// isolates (a perspective tilt and an opacity group) and under clips.

#include <glim/paint/Context.h>

#include <cmath>

namespace gradient_cases {

using glim::Color;
using glim::Rect;
using glim::paint::GradientStop;
using glim::paint::Matter;

constexpr glim::Vec2 kLogical{320, 200};

enum class Scene { Angles, Isolated, Clipped };

// CSS linear-gradient(<degrees>): 0 points up, 90 right; the line runs
// through the box's centre and reaches its far corners.
inline Matter linear(const Rect& r, float degrees, const GradientStop* stops, int count) {
  const float a = degrees * 3.14159265f / 180.f;
  const glim::Vec2 d{std::sin(a), -std::cos(a)};
  const float half = (std::fabs(r.size.x * d.x) + std::fabs(r.size.y * d.y)) * 0.5f;
  const glim::Vec2 c{r.origin.x + r.size.x * 0.5f, r.origin.y + r.size.y * 0.5f};
  return Matter::linearGradient(
    {c.x - d.x * half, c.y - d.y * half}, {c.x + d.x * half, c.y + d.y * half}, stops, count
  );
}

inline constexpr GradientStop kTwo[2] = {
  {0.f, Color{0x1660c8ff}},
  {1.f, Color{0x58b8ffff}},
};

inline constexpr GradientStop kThree[3] = {
  {0.f, Color{0xffe060ff}},
  {0.45f, Color{0xe0604aff}},
  {1.f, Color{0x302060ff}},
};

// Translucent stops interpolate premultiplied. Only on shapes whose CPU
// strips do not overlap: asymmetric radii on one side and pills paint
// their overlap twice there, which the GPU instance does not.
inline constexpr GradientStop kVeil[3] = {
  {0.f, Color{0xffe060ff}},
  {0.45f, Color{0xe0604a80}},
  {1.f, Color{0x30206000}},
};

inline constexpr GradientStop kEight[8] = {
  {0.f, Color{0xff0000ff}},
  {0.14f, Color{0xff8000ff}},
  {0.28f, Color{0xffff00ff}},
  {0.42f, Color{0x00ff00ff}},
  {0.57f, Color{0x00ffffff}},
  {0.71f, Color{0x0000ffff}},
  {0.85f, Color{0x8000ffff}},
  {1.f, Color{0xff00ffff}},
};

inline void fillRounded(glim::paint::Context& ctx, const Rect& r, glim::Radius radius, Matter m) {
  ctx.setFill(m);
  ctx.fillRounded(r, radius);
}

// Records into a frame already begun at kLogical.
inline void recordAngles(glim::paint::Context& ctx) {
  const Rect a{{16, 16}, {64, 48}};
  fillRounded(ctx, a, glim::Radius{12.f}, linear(a, 0.f, kTwo, 2));
  const Rect b{{96, 16}, {64, 48}};
  fillRounded(ctx, b, glim::Radius{16.f}, linear(b, 45.f, kVeil, 3));
  const Rect c{{176, 16}, {64, 48}};
  fillRounded(ctx, c, glim::Radius{8.f}, linear(c, 90.f, kEight, 8));
  const Rect d{{256.3f, 16.6f}, {50.5f, 47.2f}};
  fillRounded(ctx, d, glim::Radius{20.f, 4.f, 0.f, 12.f}, linear(d, 200.f, kThree, 3));

  const Rect e{{18, 82}, {60, 44}};
  ctx.setFill(linear(e, 135.f, kThree, 3));
  ctx.strokeRect(e, glim::Radius{10.f}, 3.f);
  const Rect f{{96, 80}, {64, 48}};
  fillRounded(ctx, f, glim::Radius{14.f}, Matter::radialGradient({118, 96}, 40.f, kThree, 3));
  const Rect g{{176, 80}, {64, 48}};
  ctx.setFill(linear(g, 60.f, kEight, 8));
  ctx.fill(g);
  const Rect h{{256, 80}, {48, 48}};
  fillRounded(ctx, h, glim::Radius{30.f}, linear(h, 315.f, kTwo, 2));

  // A stroke whose radius is past half its rect, and one around an empty
  // rect: a line, which keeps strips.
  const Rect s{{24, 150}, {56, 28}};
  ctx.setFill(linear(s, 90.f, kTwo, 2));
  ctx.strokeRect(s, glim::Radius{30.f}, 4.f);
  const Rect line{{88, 164}, {24, 0}};
  ctx.setFill(linear(Rect{{86, 162}, {28, 4}}, 90.f, kEight, 8));
  ctx.strokeRect(line, glim::Radius{0.f}, 4.f);

  glim::paint::GroupParams turn;
  const glim::Vec2 pivot{160, 164};
  turn.transform = glim::Mat4::translate(pivot.x, pivot.y) * glim::Mat4::rotateZ(0.35f) *
                   glim::Mat4::translate(-pivot.x, -pivot.y);
  ctx.pushGroup(turn);
  const Rect r{{120, 146}, {80, 36}};
  fillRounded(ctx, r, glim::Radius{10.f}, linear(r, 45.f, kThree, 3));
  ctx.popGroup();
}

inline void recordIsolated(glim::paint::Context& ctx) {
  glim::paint::GroupParams tilt;
  tilt.transform = glim::Mat4::translate(90, 100) * glim::Mat4::perspective(400) *
                   glim::Mat4::rotateY(0.6f) * glim::Mat4::translate(-90, -100);
  ctx.pushGroup(tilt);
  const Rect a{{30, 50}, {120, 44}};
  fillRounded(ctx, a, glim::Radius{14.f}, linear(a, 45.f, kThree, 3));
  const Rect b{{30, 110}, {120, 44}};
  fillRounded(ctx, b, glim::Radius{8.f}, linear(b, 90.f, kEight, 8));
  ctx.popGroup();

  glim::paint::GroupParams faded;
  faded.opacity = 0.6f;
  ctx.pushGroup(faded);
  const Rect c{{190, 40}, {110, 120}};
  fillRounded(ctx, c, glim::Radius{24.f}, linear(c, 0.f, kTwo, 2));
  ctx.popGroup();
}

inline void recordClipped(glim::paint::Context& ctx) {
  glim::paint::GroupParams sharp;
  sharp.clip = Rect{{30, 30}, {60, 60}};
  ctx.pushGroup(sharp);
  const Rect a{{10, 10}, {100, 60}};
  fillRounded(ctx, a, glim::Radius{18.f}, linear(a, 45.f, kThree, 3));
  ctx.popGroup();

  glim::paint::GroupParams fractional;
  fractional.clip = Rect{{130.4f, 30.6f}, {60.5f, 59.7f}};
  ctx.pushGroup(fractional);
  const Rect b{{120, 10}, {100, 60}};
  fillRounded(ctx, b, glim::Radius{18.f}, linear(b, 90.f, kEight, 8));
  ctx.popGroup();

  glim::paint::GroupParams rounded;
  rounded.clip = Rect{{230, 30}, {70, 70}};
  rounded.clipRadius = glim::Radius{20.f};
  ctx.pushGroup(rounded);
  const Rect c{{220, 20}, {90, 90}};
  fillRounded(ctx, c, glim::Radius{6.f}, linear(c, 0.f, kTwo, 2));
  ctx.popGroup();

  glim::paint::GroupParams wide;
  wide.clip = Rect{{20, 120}, {280, 60}};
  ctx.pushGroup(wide);
  const Rect d{{40, 130}, {240, 40}};
  fillRounded(ctx, d, glim::Radius{20.f}, linear(d, 90.f, kThree, 3));
  ctx.popGroup();
}

inline void record(glim::paint::Context& ctx, Scene scene) {
  ctx.setFillColor(0x202428ff);
  ctx.fill(Rect::fromSize(kLogical));
  if (scene == Scene::Angles) {
    recordAngles(ctx);
  } else if (scene == Scene::Isolated) {
    recordIsolated(ctx);
  } else {
    recordClipped(ctx);
  }
}

}  // namespace gradient_cases
