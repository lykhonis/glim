#pragma once

#include <glim/paint/FramePacket.h>
#include <glim/paint/Renderer.h>

#include <cstdint>

#include "../Strip.h"

namespace glim::paint {

struct ScissorRect {
  std::uint32_t x = 0;
  std::uint32_t y = 0;
  std::uint32_t w = 0;
  std::uint32_t h = 0;
};

// The pixels a clip's bounds cover on the viewport, through projection, on
// whole pixels; the whole viewport without a clip. An empty clip also opens
// the whole viewport, so callers draw nothing under one. A rounded clip
// cuts only to its bounds: isolate composites, which have no strips to
// fall back to, keep its corners on the GPU.
ScissorRect scissorRect(const ClipState&, const Mat4& projection, int viewportW, int viewportH);

std::uint64_t rgbaBytes(int width, int height);

struct Uniforms {
  float projection[16];
};

// A texture and the part of it, in uv, that holds an image.
struct TextureWindow {
  void* texture = nullptr;
  float u0 = 0.f;
  float v0 = 0.f;
  float u1 = 1.f;
  float v1 = 1.f;
};

struct PlateInstance {
  float rect[4];
  float uv[4];
  float extra[4];
  float pill0[4];
  float pill1[4];
  float pill2[4];
  float pill3[4];
  float radii[4];
};

struct GlassShapeU {
  float center[2];
  float halfExtent[2];
  float corner;
  float n;
  float mergeK;
  float _pad;
};

struct GlassUniforms {
  float resolution[2];
  float dpr;
  float shapeCount;
  GlassShapeU shapes[8];
  float thickness;
  float ior;
  float refDistance;
  float dispersion;
  float fresnelRange;
  float fresnelHardness;
  float fresnelIntensity;
  float glareAngle;
  float glareRange;
  float glareHardness;
  float glareConvergence;
  float glareIntensity;
  float tint[4];
  float blurEdge;
  float lumaLift;
  float lumaShadow;
  float lumaOn;
  float dimmer;
  float interactive;
  float flatten;
  float edge;
  float destUv0[2];
  float destUv1[2];
  // Material block. material: 0 glass, 1 liquid metal, 2 water.
  float material;
  float transmit;
  float rippleAmp;
  float timeSec;
  float swellAmp;
  float envSoft;
  float absorbK;
  float envLight;
  float swellScale[2];
  float swellPhase;
  float _padS;
  // Where the blurred backdrop sits in the blur texture.
  float blurUv0[2];
  float blurUv1[2];
};

static_assert(sizeof(GlassUniforms) == 448, "GlassUniforms packed std430");

void setProjection(gpu::Pass& pass, const Mat4& m);
Mat4 presentProjection(const Mat4& ortho, int degrees);
GlassUniforms makeGlassUniforms(
  const Lens& g,
  const LensPill* pills,
  int n,
  int iw,
  int ih,
  float pixelRatio,
  float u0 = 0.f,
  float v0 = 0.f,
  float u1 = 1.f,
  float v1 = 1.f
);
PlateInstance makePlate(
  float x,
  float y,
  float w,
  float h,
  float u0,
  float v0,
  float u1,
  float v1,
  bool flat,
  const BackdropPill* pills,
  int n
);
Renderer::GradientInstance gradientInstance(const GradientQuad& q);
// A gradient rounded rect, filled (strokeWidth 0) or stroked, as one
// analytic instance; nullopt when it paints nothing.
std::optional<Renderer::GradientInstance> roundedGradientInstance(
  const Rect& rect, Radius radius, float strokeWidth, const Matter& matter
);
// Composites an isolate's frame target in an open pass: through warp when
// the group is perspective-transformed or faded (and the backend has the
// pipeline), else as the rect blit.
void drawIsolate(
  gpu::Pass& pass,
  const Renderer::Pipelines& pipes,
  void* sampler,
  Stats& stats,
  void* texture,
  const Renderer::BlitInstance& rect,
  const std::optional<Mat3>& warp,
  const AlphaRamp& fade
);
void blitTexture(
  gpu::CommandEncoder& encoder,
  const Renderer::Pipelines& pipes,
  void* sampler,
  Stats& stats,
  void* dst,
  int dw,
  int dh,
  void* src,
  float x,
  float y,
  float w,
  float h,
  float u0,
  float v0,
  float u1,
  float v1,
  float r,
  float g,
  float b,
  float a
);
// Blurs the w x h px image in `source`'s window by a Gaussian of sigmaPx
// of those px, the CPU's blurCheap on the GPU: downscaled by
// blurDownscale, as separable passes whose variances sum. Taps clamp to
// the window. Returns where the result sits; `source` itself when sigmaPx
// is below kMinBlurSigmaPx or no target could be had.
TextureWindow gaussianBlur(
  gpu::CommandEncoder& encoder,
  const Renderer::Pipelines& pipes,
  void* sampler,
  gpu::Device& device,
  Renderer::TargetPool& targets,
  const TextureWindow& source,
  int w,
  int h,
  float sigmaPx,
  Stats* stats
);
// Blurs the backdrop under a w x h px plate (`backdrop`'s window) by
// sigmaPx, reading blurReachPx past its edges so they see what lies there.
// Returns the plate's window in the result.
TextureWindow frostBackdrop(
  gpu::CommandEncoder& encoder,
  const Renderer::Pipelines& pipes,
  void* sampler,
  gpu::Device& device,
  Renderer::TargetPool& targets,
  const TextureWindow& backdrop,
  int w,
  int h,
  float sigmaPx,
  Stats* stats
);
// Blur (when the material wants one), then lens-shade the frozen backdrop
// (`targets.glassSrc`) into `dst`;
// falls back to a plain blit when no lens pipeline or pills. `drawStats` is
// optional and only counts the lens draw plus the blur passes.
void encodeGlassPlate(
  gpu::CommandEncoder& encoder,
  const Renderer::Pipelines& pipes,
  void* sampler,
  gpu::Device& device,
  Renderer::TargetPool& targets,
  Stats& stats,
  Stats* drawStats,
  const Lens& mat,
  const GlassUniforms& gu,
  int pillCount,
  void* dst,
  int iw,
  int ih,
  float pixelRatio,
  const Mat4& proj,
  float u0,
  float v0,
  float u1,
  float v1
);
void* snapshotBackdrop(
  gpu::CommandEncoder& encoder,
  const Renderer::Pipelines& pipes,
  void* sampler,
  gpu::Device& device,
  Renderer::TargetPool& targets,
  int viewportW,
  int viewportH,
  void* nativeColor,
  Stats& stats
);

}  // namespace glim::paint
