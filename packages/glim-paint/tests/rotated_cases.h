#pragma once

// Every shape kind under a rotateZ world, recorded at a logical size so
// one scene renders at 1x and 2x on the software and GPU renderers
// (rendering-pipeline RP1).
//
// Known-bug baselines, 2026-11-30. These goldens record today's output:
// - gradients: the rotated path keeps the gradient axis in screen space,
//   so the linear ramp and the radial centre do not turn with the world.
//   RP3 fixes it and re-records rotated-gradients-*.png.
// - shapes: Blit and GlyphRun fall back to their axis-aligned bounds, so
//   the image and the text are drawn unrotated. RP4 re-records
//   rotated-shapes-*.png.

#include <glim/paint/Context.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace rotated_cases {

constexpr glim::Vec2 kLogical{240, 160};

enum class Scene { Shapes, Gradients };

inline std::optional<Scene> sceneNamed(std::string_view name) {
  if (name == "shapes") return Scene::Shapes;
  if (name == "gradients") return Scene::Gradients;
  return std::nullopt;
}

inline std::uint32_t checkerImage(glim::paint::Context& ctx) {
  constexpr int kSide = 8;
  std::array<std::uint8_t, kSide * kSide * 4> px{};
  for (int y = 0; y < kSide; ++y) {
    for (int x = 0; x < kSide; ++x) {
      const bool on = ((x / 2) + (y / 2)) % 2 == 0;
      const std::size_t i = static_cast<std::size_t>((y * kSide + x) * 4);
      px[i + 0] = on ? 240 : 30;
      px[i + 1] = on ? 200 : 60;
      px[i + 2] = on ? 40 : 160;
      px[i + 3] = 255;
    }
  }
  return ctx.addImage(kSide, kSide, px.data());
}

inline void recordShapes(glim::paint::Context& ctx) {
  ctx.setFillColor(0xe0604aff);
  ctx.fill(glim::Rect{{20, 20}, {50, 30}});
  ctx.setFillColor(0x4ab0e0ff);
  ctx.fillRounded(glim::Rect{{90, 20}, {50, 30}}, glim::Radius{8.f});
  ctx.setFillColor(0xf0f0f0ff);
  ctx.strokeRect(glim::Rect{{160, 20}, {50, 30}}, glim::Radius{6.f}, 3.f);
  ctx.arc(glim::paint::Arc{
    .center = {45, 95},
    .radius = 20,
    .thickness = 6,
    .startDeg = 0,
    .sweepDeg = 270,
    .matter = glim::paint::Matter::solid(glim::Color{0x60e07aff}),
  });
  ctx.polyline(glim::paint::Polyline{
    .points = {{85, 80}, {105, 110}, {125, 80}, {145, 110}},
    .width = 3,
    .dotPitch = 0,
    .matter = glim::paint::Matter::solid(glim::Color{0xf0c040ff}),
  });
  ctx.blit(glim::Rect{{165, 75}, {40, 40}}, checkerImage(ctx));
  ctx.setFillColor(0xffffffff);
  ctx.text({20, 125}, "Glim", 20.f);
}

inline void recordGradients(glim::paint::Context& ctx) {
  const glim::paint::GradientStop ramp[2] = {
    {0.f, glim::Color{0x101010ff}},
    {1.f, glim::Color{0xf0f0f0ff}},
  };
  ctx.setFill(glim::paint::Matter::linearGradient({20, 0}, {110, 0}, ramp, 2));
  ctx.fill(glim::Rect{{20, 40}, {90, 80}});
  const glim::paint::GradientStop glow[3] = {
    {0.f, glim::Color{0xffe060ff}},
    {0.5f, glim::Color{0xe0604aff}},
    {1.f, glim::Color{0x302060ff}},
  };
  ctx.setFill(glim::paint::Matter::radialGradient({150, 60}, 50.f, glow, 3));
  ctx.fillRounded(glim::Rect{{130, 40}, {90, 80}}, glim::Radius{10.f});
}

// Records into a frame already begun at kLogical.
inline void record(glim::paint::Context& ctx, Scene scene) {
  ctx.setFillColor(0x202428ff);
  ctx.fill(glim::Rect::fromSize(kLogical));
  glim::paint::GroupParams turn;
  turn.transform = glim::Mat4::translate(kLogical.x / 2, kLogical.y / 2) *
                   glim::Mat4::rotateZ(0.3f) *
                   glim::Mat4::translate(-kLogical.x / 2, -kLogical.y / 2);
  ctx.pushGroup(turn);
  if (scene == Scene::Shapes) {
    recordShapes(ctx);
  } else {
    recordGradients(ctx);
  }
  ctx.popGroup();
}

}  // namespace rotated_cases
