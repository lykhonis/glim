#include "Isolates.h"

#include <glim/paint/ColorSpace.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

#include "../BlurPlan.h"
#include "../LensMath.h"

namespace glim::paint {

ScissorRect scissorRect(
  const ClipState& clip, const Mat4& projection, int viewportW, int viewportH
) {
  const int vw = std::max(0, viewportW);
  const int vh = std::max(0, viewportH);
  if (!clip.active || vw <= 0 || vh <= 0 || emptyClip(clip)) {
    return {0, 0, static_cast<std::uint32_t>(vw), static_cast<std::uint32_t>(vh)};
  }
  const float x0 = clip.rect.origin.x;
  const float y0 = clip.rect.origin.y;
  const float x1 = x0 + clip.rect.size.x;
  const float y1 = y0 + clip.rect.size.y;
  const Vec2 corners[4] = {{x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}};
  float minX = 0.f;
  float minY = 0.f;
  float maxX = 0.f;
  float maxY = 0.f;
  for (int i = 0; i < 4; ++i) {
    const Vec4 clipP = projection * Vec4{corners[i].x, corners[i].y, 0.f, 1.f};
    const float iw = clipP.w != 0.f ? 1.f / clipP.w : 1.f;
    const float fx = (clipP.x * iw * 0.5f + 0.5f) * static_cast<float>(vw);
    const float fy = (0.5f - clipP.y * iw * 0.5f) * static_cast<float>(vh);
    if (i == 0) {
      minX = maxX = fx;
      minY = maxY = fy;
    } else {
      minX = std::min(minX, fx);
      minY = std::min(minY, fy);
      maxX = std::max(maxX, fx);
      maxY = std::max(maxY, fy);
    }
  }
  // The round trip through the projection leaves a pixel edge a hair off
  // its integer; floor or ceil of that would add a row or column.
  const auto snap = [](float v) {
    const float r = std::round(v);
    return std::fabs(v - r) <= 1e-3f ? r : v;
  };
  int x = static_cast<int>(std::floor(snap(minX)));
  int y = static_cast<int>(std::floor(snap(minY)));
  int w = static_cast<int>(std::ceil(snap(maxX))) - x;
  int h = static_cast<int>(std::ceil(snap(maxY))) - y;
  x = std::max(0, std::min(x, vw));
  y = std::max(0, std::min(y, vh));
  w = std::max(0, std::min(w, vw - x));
  h = std::max(0, std::min(h, vh - y));
  return {
    static_cast<std::uint32_t>(x),
    static_cast<std::uint32_t>(y),
    static_cast<std::uint32_t>(w),
    static_cast<std::uint32_t>(h)
  };
}

void setProjection(gpu::Pass& pass, const Mat4& m) {
  Uniforms u{};
  std::memcpy(u.projection, m.m, sizeof(u.projection));
  pass.setBytes(1, &u, sizeof(u));
}

Mat4 presentProjection(const Mat4& ortho, int degrees) {
  if (degrees == 0) {
    return ortho;
  }
  Mat4 r = Mat4::identity();
  switch (degrees) {
    case 90:
      r.m[0] = 0.f;
      r.m[1] = 1.f;
      r.m[4] = -1.f;
      r.m[5] = 0.f;
      break;
    case 180:
      r.m[0] = -1.f;
      r.m[5] = -1.f;
      break;
    case 270:
      r.m[0] = 0.f;
      r.m[1] = -1.f;
      r.m[4] = 1.f;
      r.m[5] = 0.f;
      break;
    default:
      return ortho;
  }
  return r * ortho;
}

GlassUniforms makeGlassUniforms(
  const Lens& g,
  const LensPill* pills,
  int n,
  int iw,
  int ih,
  float pixelRatio,
  float u0,
  float v0,
  float u1,
  float v1
) {
  GlassUniforms u{};
  u.resolution[0] = static_cast<float>(iw);
  u.resolution[1] = static_cast<float>(ih);
  u.dpr = pixelRatio > 0.f ? pixelRatio : 1.f;
  const int count = std::max(0, std::min(kMaxLensPills, n));
  u.shapeCount = static_cast<float>(count);
  for (int i = 0; i < count; ++i) {
    const LensPill& p = (pills && n > 0) ? pills[i] : LensPill{};
    Rect r = p.rect;
    u.shapes[i].center[0] = r.origin.x + r.size.x * 0.5f;
    u.shapes[i].center[1] = r.origin.y + r.size.y * 0.5f;
    u.shapes[i].halfExtent[0] = r.size.x * 0.5f;
    u.shapes[i].halfExtent[1] = r.size.y * 0.5f;
    u.shapes[i].corner = p.radius;
    u.shapes[i].n = p.superellipseN > 0.f ? p.superellipseN : 4.f;
    u.shapes[i].mergeK = g.mergeKPx;
  }
  const bool ident = g.variant == LensVariant::Identity;
  const bool isGlass = g.material == LensMaterial::Glass;
  const bool isMetal = g.material == LensMaterial::LiquidMetal;
  // Same size scale as the glassSurface gutter, from the pills' bbox.
  float bx0 = 0.f;
  float by0 = 0.f;
  float bx1 = 0.f;
  float by1 = 0.f;
  for (int i = 0; i < count; ++i) {
    const LensPill& q = (pills && n > 0) ? pills[i] : LensPill{};
    const float x0 = q.rect.origin.x;
    const float y0 = q.rect.origin.y;
    const float x1 = x0 + q.rect.size.x;
    const float y1 = y0 + q.rect.size.y;
    if (i == 0 || x0 < bx0) {
      bx0 = x0;
    }
    if (i == 0 || y0 < by0) {
      by0 = y0;
    }
    if (i == 0 || x1 > bx1) {
      bx1 = x1;
    }
    if (i == 0 || y1 > by1) {
      by1 = y1;
    }
  }
  const Rect plateBox{{bx0, by0}, {std::max(0.f, bx1 - bx0), std::max(0.f, by1 - by0)}};
  u.thickness = ident ? 0.f : lensThicknessFor(g, plateBox);
  u.ior = g.ior;
  u.refDistance = g.refDistance;
  u.dispersion = (ident || g.flatten) ? 0.f : g.dispersion;
  u.fresnelRange = 18.f;
  u.fresnelHardness = 0.0f;
  u.fresnelIntensity = ident ? 0.f : (g.flatten ? 0.02f : (isMetal ? 0.9f : 0.04f));  // Schlick F0
  u.glareAngle = lens::kKeyLightAngle;
  u.glareRange = 14.f;
  u.glareHardness = 0.0f;
  u.glareConvergence = 0.7f;
  u.glareIntensity = ident || g.flatten ? 0.f : 0.9f;
  u.tint[0] = srgbToLinear(g.tint.red());
  u.tint[1] = srgbToLinear(g.tint.green());
  u.tint[2] = srgbToLinear(g.tint.blue());
  u.tint[3] = g.tint.alpha();
  u.blurEdge = (!isGlass || g.variant != LensVariant::Regular) ? 0.f : 1.f;
  u.lumaLift = 0.55f;
  u.lumaShadow = 0.06f;
  // A set tint is the designed wash: no luma lift on top (CPU parity).
  u.lumaOn =
    (!ident && !g.flatten && isGlass && g.variant == LensVariant::Regular && g.tint.alpha() == 0.f)
      ? 1.f
      : 0.f;
  u.dimmer = (!ident && !g.flatten && isGlass && g.variant == LensVariant::Clear) ? 0.35f : 0.f;
  u.interactive = g.interactive ? 1.f : 0.f;
  u.flatten = g.flatten ? 1.f : 0.f;
  u.edge = static_cast<float>(static_cast<std::uint8_t>(g.edge));
  u.destUv0[0] = u0;
  u.destUv0[1] = v0;
  u.destUv1[0] = u1;
  u.destUv1[1] = v1;
  u.material = static_cast<float>(static_cast<int>(g.material));
  u.transmit = g.transmit;
  u.rippleAmp = g.rippleAmp;
  u.timeSec = lensRipples(g) ? g.timeSec : 0.f;
  u.swellAmp = g.swellAmp;
  u.envSoft = g.envSoft;
  u.absorbK = g.absorbK;
  u.envLight = g.envLight;
  u.swellScale[0] = g.swellScale.x;
  u.swellScale[1] = g.swellScale.y;
  u.swellPhase = lensSwellPhase(g);
  u._padS = 0.f;
  return u;
}

namespace {

void packPill(float* dst, const BackdropPill& pill) {
  dst[0] = pill.rect.origin.x;
  dst[1] = pill.rect.origin.y;
  dst[2] = pill.rect.size.x;
  dst[3] = pill.rect.size.y;
}

// One Gaussian pass into the dw x dh top-left of `dst`, reading `source`'s
// window one uv step (stepU, stepV) per output texel and no further along
// the pass than `last`.
void blur1dPass(
  gpu::CommandEncoder& encoder,
  const Renderer::Pipelines& pipes,
  void* sampler,
  void* dst,
  int dw,
  int dh,
  const TextureWindow& source,
  float sigma,
  float stepU,
  float stepV,
  float last,
  Stats* stats
) {
  gpu::PassDesc d;
  d.nativeColor = dst;
  d.load = gpu::LoadOp::Clear;
  d.clear = {0, 0, 0, 0};
  d.viewportW = dw;
  d.viewportH = dh;
  gpu::Pass p = encoder.beginPass(d);
  setProjection(p, Mat4::orthoYDown(0, 0, static_cast<float>(dw), static_cast<float>(dh)));
  Renderer::BlitInstance inst{};
  inst.rect[2] = static_cast<float>(dw);
  inst.rect[3] = static_cast<float>(dh);
  inst.uv[0] = source.u0;
  inst.uv[1] = source.v0;
  inst.uv[2] = source.u1;
  inst.uv[3] = source.v1;
  inst.extra[0] = sigma;
  inst.extra[1] = stepU;
  inst.extra[2] = stepV;
  inst.extra[3] = last;
  p.setPipeline(pipes.blur1d);
  p.setBytes(0, &inst, sizeof(inst));
  p.setFragmentBytes(0, &inst, sizeof(inst));
  p.setFragmentTexture(0, source.texture);
  p.setFragmentSampler(0, sampler);
  p.draw(6, 1, 0, 0);
  if (stats) {
    stats->draws += 1;
  }
  p.end();
}

// How a blur runs: on the image downscaled `scale` times, as n pairs of
// separable passes of sigma output texels each, whose variances sum.
struct BlurPasses {
  int scale = 1;
  int n = 1;
  float sigma = 0.f;
};

// The kernel reaches 3 sigma in 12 taps.
constexpr float kPassSigma = 4.f;

int blurredSize(int px, int scale) { return std::max(1, px / scale); }

// A Gaussian of sigmaPx, planned as the CPU's blurCheap plans it.
BlurPasses gaussianPasses(float sigmaPx) {
  const int scale = blurDownscale(sigmaPx);
  const float small = sigmaPx / static_cast<float>(scale);
  const float ratio = small / kPassSigma;
  const int n = std::max(1, static_cast<int>(std::ceil(ratio * ratio)));
  return {scale, n, small / std::sqrt(static_cast<float>(n))};
}

// Glass's tuned blur, kept as it looked before blurs became Gaussian: its
// first pass steps one source texel, so it is wider across than down.
BlurPasses glassPasses(float sigmaFull) {
  int div = 2;
  float sigmaEff = sigmaFull;
  while (sigmaEff > kPassSigma && div < 8) {
    div *= 2;
    sigmaEff = sigmaFull * 2.f / static_cast<float>(div);
  }
  const float ratio = sigmaEff / kPassSigma;
  const int n = std::max(1, static_cast<int>(std::ceil(ratio * ratio)));
  return {div, n, sigmaEff / std::sqrt(static_cast<float>(n))};
}

// Runs `passes` over the w x h px image in `source`'s window into the
// top-left of the grow-only blur targets. The first pass steps firstStepV
// in uv per output row and reads freely; the rest stay inside what the
// passes wrote. They also write one texel past the result's right and
// bottom, blurred from the source like the rest, so sampling the result's
// edge never reaches cleared texels, whatever size the targets have grown
// to. `source` when no target could be had.
TextureWindow runBlur(
  gpu::CommandEncoder& encoder,
  const Renderer::Pipelines& pipes,
  void* sampler,
  gpu::Device& device,
  Renderer::TargetPool& targets,
  const TextureWindow& source,
  int w,
  int h,
  const BlurPasses& passes,
  float firstStepV,
  Stats* stats
) {
  const int bw = blurredSize(w, passes.scale);
  const int bh = blurredSize(h, passes.scale);
  const int rw = bw + 1;
  const int rh = bh + 1;
  if (!targets.grow(device, targets.glassBlurTmp, {rw, rh}) ||
      !targets.grow(device, targets.glassBlur, {rw, rh})) {
    return source;
  }
  const gpu::FrameTarget& tmp = targets.glassBlurTmp;
  const gpu::FrameTarget& out = targets.glassBlur;
  const auto windowOf = [](const gpu::FrameTarget& t, int cw, int ch) {
    return TextureWindow{
      t.native(),
      0.f,
      0.f,
      static_cast<float>(cw) / static_cast<float>(t.width()),
      static_cast<float>(ch) / static_cast<float>(t.height())
    };
  };
  const TextureWindow apron{
    source.texture,
    source.u0,
    source.v0,
    source.u1 + (source.u1 - source.u0) / static_cast<float>(bw),
    source.v1 + (source.v1 - source.v0) / static_cast<float>(bh)
  };
  const float tmpStepU = 1.f / static_cast<float>(tmp.width());
  const float outStepV = 1.f / static_cast<float>(out.height());
  const float tmpLastU = (static_cast<float>(rw) - 0.5f) * tmpStepU;
  const float outLastV = (static_cast<float>(rh) - 0.5f) * outStepV;
  constexpr float kAnywhere = 1e6f;
  const float sigma = passes.sigma;
  blur1dPass(
    encoder, pipes, sampler, tmp.native(), rw, rh, apron, sigma, 0.f, firstStepV, kAnywhere, stats
  );
  const auto across = [&]() {
    blur1dPass(
      encoder,
      pipes,
      sampler,
      out.native(),
      rw,
      rh,
      windowOf(tmp, rw, rh),
      sigma,
      tmpStepU,
      0.f,
      tmpLastU,
      stats
    );
  };
  across();
  for (int i = 1; i < passes.n; ++i) {
    blur1dPass(
      encoder,
      pipes,
      sampler,
      tmp.native(),
      rw,
      rh,
      windowOf(out, rw, rh),
      sigma,
      0.f,
      outStepV,
      outLastV,
      stats
    );
    across();
  }
  return windowOf(out, bw, bh);
}

}  // namespace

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
) {
  PlateInstance p{};
  p.rect[0] = x;
  p.rect[1] = y;
  p.rect[2] = w;
  p.rect[3] = h;
  p.uv[0] = u0;
  p.uv[1] = v0;
  p.uv[2] = u1;
  p.uv[3] = v1;
  const int count = n > 0 ? n : 1;
  p.extra[3] = static_cast<float>(count | (flat ? 8 : 0));
  if (pills && n > 0) {
    packPill(p.pill0, pills[0]);
    p.radii[0] = pills[0].radius;
    if (n > 1) {
      packPill(p.pill1, pills[1]);
      p.radii[1] = pills[1].radius;
    }
    if (n > 2) {
      packPill(p.pill2, pills[2]);
      p.radii[2] = pills[2].radius;
    }
    if (n > 3) {
      packPill(p.pill3, pills[3]);
      p.radii[3] = pills[3].radius;
    }
  } else {
    p.pill0[2] = w;
    p.pill0[3] = h;
    p.radii[0] = 0.f;
  }
  return p;
}

std::uint64_t Renderer::TargetPool::bytes() const {
  std::uint64_t total = 0;
  for (const gpu::FrameTarget* t : {&backdrop, &glassSrc, &glassBlurTmp, &glassBlur}) {
    if (t->native()) total += rgbaBytes(t->width(), t->height());
  }
  for (const gpu::FrameTarget& t : pooled) {
    if (t.native()) total += rgbaBytes(t.width(), t.height());
  }
  return total;
}

bool Renderer::TargetPool::ensure(
  gpu::Device& device, gpu::FrameTarget& target, gpu::FrameTargetDesc desc
) {
  desc.width = std::max(1, desc.width);
  desc.height = std::max(1, desc.height);
  if (target.native() && target.width() == desc.width && target.height() == desc.height) {
    return true;
  }
  auto created = device.createFrameTarget(desc);
  if (!created.ok()) return false;
  if (target.native()) retired.push_back(std::move(target));
  target = std::move(created.value());
  return true;
}

bool Renderer::TargetPool::grow(
  gpu::Device& device, gpu::FrameTarget& target, gpu::FrameTargetDesc desc
) {
  const auto pow2 = [](int n) {
    return static_cast<int>(std::bit_ceil(static_cast<unsigned>(std::max(1, n))));
  };
  desc.width = std::max(pow2(desc.width), target.width());
  desc.height = std::max(pow2(desc.height), target.height());
  return ensure(device, target, desc);
}

gpu::FrameTarget* Renderer::TargetPool::acquire(gpu::Device& device, int w, int h) {
  const TargetSlots::Lease lease = slots.acquire(w, h);
  if (lease.index == pooled.size()) pooled.emplace_back();
  gpu::FrameTarget& target = pooled[lease.index];
  if (lease.fresh) {
    const TargetSlots::Slot& slot = slots.slots()[lease.index];
    ensure(device, target, {slot.w, slot.h});
  }
  return &target;
}

void Renderer::TargetPool::nextFrame(gpu::Device& device) {
  for (gpu::FrameTarget& t : retired) device.destroyFrameTarget(t);
  retired.clear();
  for (const std::size_t i : slots.nextFrame()) device.destroyFrameTarget(pooled[i]);
}

void drawIsolate(
  gpu::Pass& pass,
  const Renderer::Pipelines& pipes,
  void* sampler,
  Stats& stats,
  void* texture,
  const Renderer::BlitInstance& rect,
  const std::optional<Mat3>& warp,
  const AlphaRamp& fade
) {
  if (warp && pipes.warp.native()) {
    Renderer::WarpInstance w{};
    std::copy(std::begin(warp->m), std::end(warp->m), w.h);
    std::copy(std::begin(rect.uv), std::end(rect.uv), w.uv);
    std::copy(std::begin(rect.extra), std::end(rect.extra), w.extra);
    w.fade[0] = fade.origin.x;
    w.fade[1] = fade.origin.y;
    w.fade[2] = fade.step.x;
    w.fade[3] = fade.step.y;
    w.alphas[0] = fade.fromAlpha;
    w.alphas[1] = fade.toAlpha;
    pass.setPipeline(pipes.warp);
    pass.setBytes(0, &w, sizeof(w));
  } else {
    pass.setPipeline(pipes.blitLinear);
    pass.setBytes(0, &rect, sizeof(rect));
  }
  pass.setFragmentTexture(0, texture);
  pass.setFragmentSampler(0, sampler);
  pass.draw(6, 1, 0, 0);
  stats.draws += 1;
  stats.instances += 1;
}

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
) {
  if (!dst || !src || dw <= 0 || dh <= 0) {
    return;
  }
  gpu::PassDesc d;
  d.nativeColor = dst;
  d.load = gpu::LoadOp::Clear;
  d.clear = {0, 0, 0, 0};
  d.viewportW = dw;
  d.viewportH = dh;
  gpu::Pass p = encoder.beginPass(d);
  setProjection(p, Mat4::orthoYDown(0, 0, static_cast<float>(dw), static_cast<float>(dh)));
  Renderer::BlitInstance blit{};
  blit.rect[0] = x;
  blit.rect[1] = y;
  blit.rect[2] = w;
  blit.rect[3] = h;
  blit.uv[0] = u0;
  blit.uv[1] = v0;
  blit.uv[2] = u1;
  blit.uv[3] = v1;
  blit.extra[0] = r;
  blit.extra[1] = g;
  blit.extra[2] = b;
  blit.extra[3] = a;
  p.setPipeline(pipes.blitLinear);
  p.setBytes(0, &blit, sizeof(blit));
  p.setFragmentTexture(0, src);
  p.setFragmentSampler(0, sampler);
  p.draw(6, 1, 0, 0);
  stats.draws += 1;
  p.end();
}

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
) {
  if (sigmaPx < kMinBlurSigmaPx || w < 2 || h < 2 || !source.texture || !pipes.blur1d.native()) {
    return source;
  }
  const BlurPasses passes = gaussianPasses(sigmaPx);
  // The first pass also downscales: one step is one output row of source.
  const float firstStepV =
    (source.v1 - source.v0) / static_cast<float>(blurredSize(h, passes.scale));
  return runBlur(encoder, pipes, sampler, device, targets, source, w, h, passes, firstStepV, stats);
}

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
) {
  const int reach = blurReachPx(sigmaPx);
  const float padU =
    (backdrop.u1 - backdrop.u0) * static_cast<float>(reach) / static_cast<float>(std::max(1, w));
  const float padV =
    (backdrop.v1 - backdrop.v0) * static_cast<float>(reach) / static_cast<float>(std::max(1, h));
  const int pw = w + 2 * reach;
  const int ph = h + 2 * reach;
  const TextureWindow padded{
    backdrop.texture, backdrop.u0 - padU, backdrop.v0 - padV, backdrop.u1 + padU, backdrop.v1 + padV
  };
  const TextureWindow blurred =
    gaussianBlur(encoder, pipes, sampler, device, targets, padded, pw, ph, sigmaPx, stats);
  const float du = (blurred.u1 - blurred.u0) / static_cast<float>(pw);
  const float dv = (blurred.v1 - blurred.v0) / static_cast<float>(ph);
  return TextureWindow{
    blurred.texture,
    blurred.u0 + du * static_cast<float>(reach),
    blurred.v0 + dv * static_cast<float>(reach),
    blurred.u1 - du * static_cast<float>(reach),
    blurred.v1 - dv * static_cast<float>(reach)
  };
}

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
) {
  void* const sharp = targets.glassSrc.native();
  if (!sharp) {
    return;
  }
  const TextureWindow sharpWindow{sharp, u0, v0, u1, v1};
  TextureWindow blur = sharpWindow;
  const float blurR = lensBlurRadius(mat);
  if (blurR > 0.f && pipes.blur1d.native() && !mat.flatten && targets.glassSrc.native()) {
    const float sourceTexelV = 1.f / static_cast<float>(targets.glassSrc.height());
    blur = runBlur(
      encoder,
      pipes,
      sampler,
      device,
      targets,
      sharpWindow,
      iw,
      ih,
      glassPasses(blurR * pixelRatio * 0.5f),
      sourceTexelV,
      drawStats
    );
  }
  GlassUniforms lens = gu;
  lens.blurUv0[0] = blur.u0;
  lens.blurUv0[1] = blur.v0;
  lens.blurUv1[0] = blur.u1;
  lens.blurUv1[1] = blur.v1;
  if (pipes.glass.native() && pillCount > 0) {
    gpu::PassDesc plate;
    plate.nativeColor = dst;
    plate.load = gpu::LoadOp::Clear;
    plate.clear = {0, 0, 0, 0};
    plate.viewportW = iw;
    plate.viewportH = ih;
    gpu::Pass gp = encoder.beginPass(plate);
    setProjection(gp, proj);
    gp.setPipeline(pipes.glass);
    gp.setBytes(0, &lens, sizeof(lens));
    gp.setFragmentBytes(0, &lens, sizeof(lens));
    gp.setFragmentTexture(0, sharp);
    gp.setFragmentTexture(1, blur.texture);
    gp.setFragmentSampler(0, sampler);
    gp.setFragmentSampler(1, sampler);
    gp.draw(6, 1, 0, 0);
    if (drawStats) {
      drawStats->draws += 1;
    }
    gp.end();
  } else {
    blitTexture(
      encoder,
      pipes,
      sampler,
      stats,
      dst,
      iw,
      ih,
      sharp,
      0.f,
      0.f,
      static_cast<float>(iw),
      static_cast<float>(ih),
      u0,
      v0,
      u1,
      v1,
      1.f,
      1.f,
      1.f,
      1.f
    );
  }
}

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
) {
  const int hw = std::max(1, viewportW / 2);
  const int hh = std::max(1, viewportH / 2);
  if (!targets.ensure(device, targets.backdrop, {.width = hw, .height = hh, .mipmaps = true})) {
    return nullptr;
  }
  if (encoder.copyColorTo(targets.backdrop)) {
    encoder.generateMips(targets.backdrop);
    return targets.backdrop.native();
  }
  void* src = nativeColor ? nativeColor : device.colorNative();
  if (!src) {
    return nullptr;
  }
  gpu::PassDesc down;
  down.nativeColor = targets.backdrop.native();
  down.load = gpu::LoadOp::DontCare;
  down.viewportW = hw;
  down.viewportH = hh;
  gpu::Pass dp = encoder.beginPass(down);
  setProjection(dp, Mat4::orthoYDown(0, 0, static_cast<float>(hw), static_cast<float>(hh)));
  Renderer::BlitInstance blit{};
  blit.rect[0] = 0.f;
  blit.rect[1] = 0.f;
  blit.rect[2] = static_cast<float>(hw);
  blit.rect[3] = static_cast<float>(hh);
  blit.uv[2] = 1.f;
  blit.uv[3] = 1.f;
  blit.extra[0] = 1.f;
  blit.extra[1] = 1.f;
  blit.extra[2] = 1.f;
  blit.extra[3] = 1.f;
  dp.setPipeline(pipes.blitLinear);
  dp.setBytes(0, &blit, sizeof(blit));
  dp.setFragmentTexture(0, src);
  dp.setFragmentSampler(0, sampler);
  dp.draw(6, 1, 0, 0);
  stats.draws += 1;
  dp.end();
  encoder.generateMips(targets.backdrop);
  return targets.backdrop.native();
}

}  // namespace glim::paint
