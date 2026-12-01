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
};

static_assert(sizeof(GlassUniforms) == 432, "GlassUniforms packed std430");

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
  float sigma,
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
void* blurGlass(
  gpu::CommandEncoder& encoder,
  const Renderer::Pipelines& pipes,
  void* sampler,
  gpu::Device& device,
  Renderer::TargetPool& targets,
  void* sharp,
  int contentW,
  int contentH,
  float su0,
  float sv0,
  float su1,
  float sv1,
  float sigmaFull,
  Stats* stats
);
// Blur (when the material wants one), then lens-shade `sharp` into `dst`;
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
  void* sharp,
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
