#include <glim/assert.h>
#include <glim/paint/ColorSpace.h>
#include <glim/paint/Renderer.h>
#include <glim/paint/Reuse.h>

#include <algorithm>
#include <chrono>
#include <cmath>

#include "../GroupOrder.h"
#include "../IsolateSurface.h"
#include "../Strip.h"
#include "../StripRows.h"
#include "DrawList.h"
#include "Isolates.h"

namespace glim::paint {

namespace {

constexpr unsigned kWarmupSubmitFrames = 30;

// The rounded-rect instance needs a rect with area: a stroke around an
// empty rect (a line) keeps strips.
bool instanceCovers(const Rect& rect) { return rect.size.x > 0.f && rect.size.y > 0.f; }

// The scissor cuts an instance to a sharp clip; a rounded clip's corners
// need strips. Like span quads, it rounds a fractional clip edge to whole
// pixels where the CPU blends the partial one.
bool scissorClips(const ClipState& clip) { return !clip.active || sharp(clip.radius); }

// Whether a rounded rect's antialiased bounds reach into the clip rect.
bool overlaps(const Rect& rect, float strokeWidth, const Rect& clipRect) {
  const float pad = strokeWidth * 0.5f + 1.f;
  const Rect bounds{
    {rect.origin.x - pad, rect.origin.y - pad}, {rect.size.x + 2.f * pad, rect.size.y + 2.f * pad}
  };
  const Rect hit = intersectRect(bounds, clipRect);
  return hit.size.x > 0.f && hit.size.y > 0.f;
}

}  // namespace

DrawList Renderer::buildDrawList(
  const Group& group,
  const Mat4& projection,
  int viewportW,
  int viewportH,
  void* nativeColor,
  float pixelRatio,
  Vec2 logicalSize,
  const Mat4& extraRoot
) {
  DrawList list;
  list.projection = projection;
  list.viewportW = viewportW;
  list.viewportH = viewportH;
  list.nativeColor = nativeColor;

  batch_.clearAll();

  const auto scissorFor = [&list](const ClipState& clip) {
    list.cmds.push_back(DrawList::Scissor{clip});
  };

  Blend activeBlend = group.params.blend;
  const auto flushActive = [&](Blend b) {
    list.take(RunKind::Solid, b, batch_);
    list.take(RunKind::Rounded, b, batch_);
    list.take(RunKind::Gradient, b, batch_);
    list.take(RunKind::Blit, b, batch_);
    list.take(RunKind::Glyph, b, batch_);
  };
  const auto ensureBlend = [&](Blend b) {
    if (b != activeBlend) {
      flushActive(activeBlend);
      activeBlend = b;
    }
  };
  auto addQuad = [this](const Quad& q) {
    SolidInstance inst{};
    inst.rect[0] = q.x;
    inst.rect[1] = q.y;
    inst.rect[2] = q.w;
    inst.rect[3] = q.h;
    inst.color[0] = q.r;
    inst.color[1] = q.g;
    inst.color[2] = q.b;
    inst.color[3] = q.a;
    batch_.solid.push_back(inst);
  };
  auto pushGradient = [this, &list, &activeBlend](const GradientInstance& inst) {
    list.take(RunKind::Solid, activeBlend, batch_);
    list.take(RunKind::Rounded, activeBlend, batch_);
    list.take(RunKind::Blit, activeBlend, batch_);
    list.take(RunKind::Glyph, activeBlend, batch_);
    batch_.gradient.push_back(inst);
  };
  auto addGradient = [&pushGradient](const GradientQuad& q) {
    if (q.w <= 0.f || q.h <= 0.f || q.coverage <= 1e-4f || q.stopCount == 0) {
      return;
    }
    pushGradient(gradientInstance(q));
  };
  auto addBlit = [this, &list, &activeBlend](const BlitQuad& q) {
    void* tex = textures_.get(q.imageId);
    if (!tex) {
      return;
    }
    list.take(RunKind::Solid, activeBlend, batch_);
    list.take(RunKind::Rounded, activeBlend, batch_);
    list.take(RunKind::Gradient, activeBlend, batch_);
    BlitInstance inst{};
    inst.rect[0] = q.x;
    inst.rect[1] = q.y;
    inst.rect[2] = q.w;
    inst.rect[3] = q.h;
    inst.uv[0] = q.u0;
    inst.uv[1] = q.v0;
    inst.uv[2] = q.u1;
    inst.uv[3] = q.v1;
    inst.extra[0] = q.r;
    inst.extra[1] = q.g;
    inst.extra[2] = q.b;
    inst.extra[3] = q.a;
    if (q.sdf) {
      list.take(RunKind::Blit, activeBlend, batch_);
      if (batch_.glyphTex && batch_.glyphTex != tex) {
        list.take(RunKind::Glyph, activeBlend, batch_);
      }
      batch_.glyphTex = tex;
      batch_.glyph.push_back(inst);
      return;
    }
    list.take(RunKind::Glyph, activeBlend, batch_);
    if (batch_.blitTex && batch_.blitTex != tex) {
      list.take(RunKind::Blit, activeBlend, batch_);
    }
    batch_.blitTex = tex;
    batch_.blit.push_back(inst);
  };

  GroupOrder runs;
  bool snapshotted = false;

  const auto emitTree =
    [&](auto& self, const Group& g, const Mat4& extra, const ClipState& parentClip) -> void {
    const ClipState clip = intersectClip(parentClip, clipOf(g.params, extra));
    ensureBlend(g.params.blend);
    flushActive(activeBlend);
    scissorFor(clip);
    const auto addRoundedGradient = [&clip, &pushGradient, &addGradient](
                                      const Shape& xf,
                                      const Rect& rect,
                                      const Radius& radius,
                                      float strokeWidth,
                                      const Matter& matter
                                    ) {
      if (!instanceCovers(rect) || !scissorClips(clip)) {
        std::vector<Quad> unused;
        std::vector<BlitQuad> unusedBlits;
        std::vector<GradientQuad> grads;
        appendShape(unused, unusedBlits, grads, xf, clip);
        for (const GradientQuad& g : grads) {
          addGradient(g);
        }
        return;
      }
      if (clip.active && !overlaps(rect, strokeWidth, clip.rect)) {
        return;
      }
      if (const std::optional<GradientInstance> inst =
            roundedGradientInstance(rect, radius, strokeWidth, matter)) {
        pushGradient(*inst);
      }
    };
    const auto addRounded =
      [this, &list, &clip, &addQuad, &addRoundedGradient, &activeBlend](const Shape& xf) {
        if (const auto* r = std::get_if<FillRounded>(&xf); r && r->matter.isGradient()) {
          addRoundedGradient(xf, r->rect, r->radius, 0.f, r->matter);
          return;
        }
        if (const auto* st = std::get_if<Stroke>(&xf); st && st->matter.isGradient()) {
          if (st->width > kEps) {
            addRoundedGradient(xf, st->rect, st->radius, st->width, st->matter);
          }
          return;
        }
        list.take(RunKind::Blit, activeBlend, batch_);
        list.take(RunKind::Glyph, activeBlend, batch_);
        list.take(RunKind::Gradient, activeBlend, batch_);
        if (pipes_.rounded.native()) {
          RoundedInstance inst{};
          const Rect* rect = nullptr;
          const Radius* radius = nullptr;
          const Matter* matter = nullptr;
          float strokeWidth = 0.f;
          if (const auto* r = std::get_if<FillRounded>(&xf)) {
            rect = &r->rect;
            radius = &r->radius;
            matter = &r->matter;
          } else if (const auto* st = std::get_if<Stroke>(&xf)) {
            rect = &st->rect;
            radius = &st->radius;
            matter = &st->matter;
            strokeWidth = st->width;
          }
          if (!rect || !radius || !matter) {
            return;
          }
          inst.rect[0] = rect->origin.x;
          inst.rect[1] = rect->origin.y;
          inst.rect[2] = rect->size.x;
          inst.rect[3] = rect->size.y;
          inst.radii[0] = radius->lt;
          inst.radii[1] = radius->rt;
          inst.radii[2] = radius->lb;
          inst.radii[3] = radius->rb;
          const Vec4 premul = premulLinear(matter->color);
          inst.color[0] = premul.x;
          inst.color[1] = premul.y;
          inst.color[2] = premul.z;
          inst.color[3] = premul.w;
          inst.extra[0] = strokeWidth;
          batch_.rounded.push_back(inst);
          return;
        }
        std::vector<Quad> quads;
        std::vector<BlitQuad> unused;
        std::vector<GradientQuad> unusedGrads;
        appendShape(quads, unused, unusedGrads, xf, clip);
        list.take(RunKind::Rounded, activeBlend, batch_);
        list.take(RunKind::Gradient, activeBlend, batch_);
        for (const Quad& q : quads) {
          addQuad(q);
        }
      };
    const auto emitShape = [&](const Shape& s) {
      // Rotated worlds can't use the instanced rounded/fast paths
      // (they're axis-aligned). Tessellate to small quads instead.
      if (!isAxisAligned(extra)) {
        std::vector<Quad> quads;
        std::vector<BlitQuad> blits;
        std::vector<GradientQuad> grads;
        appendShapeWorld(quads, blits, grads, s, extra, clip, Rect{{0.f, 0.f}, logicalSize});
        list.take(RunKind::Blit, activeBlend, batch_);
        list.take(RunKind::Glyph, activeBlend, batch_);
        list.take(RunKind::Rounded, activeBlend, batch_);
        list.take(RunKind::Gradient, activeBlend, batch_);
        for (const Quad& q : quads) {
          addQuad(q);
        }
        for (const GradientQuad& gr : grads) {
          addGradient(gr);
        }
        for (const BlitQuad& b : blits) {
          addBlit(b);
        }
        return;
      }
      const Shape xf = transformShape(extra, s);
      if (const auto* fill = std::get_if<FillRect>(&xf)) {
        list.take(RunKind::Blit, activeBlend, batch_);
        list.take(RunKind::Glyph, activeBlend, batch_);
        list.take(RunKind::Rounded, activeBlend, batch_);
        list.take(RunKind::Gradient, activeBlend, batch_);
        if (fill->matter.isGradient()) {
          std::vector<Quad> unused;
          std::vector<BlitQuad> unusedBlits;
          std::vector<GradientQuad> grads;
          appendShape(unused, unusedBlits, grads, xf, clip);
          for (const GradientQuad& g : grads) {
            addGradient(g);
          }
          return;
        }
        if (!clip.active) {
          const Vec4 p = premulLinear(fill->matter.color);
          Quad q;
          q.x = fill->rect.origin.x;
          q.y = fill->rect.origin.y;
          q.w = fill->rect.size.x;
          q.h = fill->rect.size.y;
          q.r = p.x;
          q.g = p.y;
          q.b = p.z;
          q.a = p.w;
          addQuad(q);
        } else {
          std::vector<Quad> quads;
          std::vector<BlitQuad> unused;
          std::vector<GradientQuad> unusedGrads;
          appendShape(quads, unused, unusedGrads, xf, clip);
          for (const Quad& q : quads) {
            addQuad(q);
          }
        }
      } else if (std::get_if<FillRounded>(&xf) || std::get_if<Stroke>(&xf)) {
        addRounded(xf);
      } else if (std::get_if<FillChamfer>(&xf) || std::get_if<StrokeChamfer>(&xf) ||
                 std::get_if<Arc>(&xf) || std::get_if<Polyline>(&xf)) {
        // Tessellated to quads/gradients (no instanced chamfer/arc path).
        list.take(RunKind::Blit, activeBlend, batch_);
        list.take(RunKind::Glyph, activeBlend, batch_);
        list.take(RunKind::Rounded, activeBlend, batch_);
        list.take(RunKind::Gradient, activeBlend, batch_);
        std::vector<Quad> quads;
        std::vector<BlitQuad> unused;
        std::vector<GradientQuad> grads;
        appendShape(quads, unused, grads, xf, clip);
        for (const Quad& q : quads) {
          addQuad(q);
        }
        for (const GradientQuad& gr : grads) {
          addGradient(gr);
        }
      } else if (std::get_if<Blit>(&xf) || std::get_if<GlyphRun>(&xf)) {
        std::vector<Quad> unused;
        std::vector<BlitQuad> blits;
        std::vector<GradientQuad> unusedGrads;
        appendShape(unused, blits, unusedGrads, xf, clip);
        for (const BlitQuad& q : blits) {
          addBlit(q);
        }
      }
    };
    visitGroup(g, emitShape, [&](const Group& childRef) {
      const Group* child = &childRef;
      const bool backdrop = hasBackdrop(*child);
      const bool glassWork = hasGlassWork(*child);
      if (runs.next(backdrop, glassWork)) {
        list.cmds.push_back(DrawList::GlassRun{});
      }
      if (needsIsolate(*child)) {
        flushActive(activeBlend);
        DrawList::Isolate iso;
        iso.backdrop = backdrop;
        iso.glass = glassWork;
        iso.resumeClip = clip;
        if (backdrop && !snapshotted) {
          iso.snapshot = true;
          snapshotted = true;
          stats_.backdropCount = 1;
        }
        if (glassWork) {
          ++stats_.glassPassCount;
        }
        GLIM_ASSERT(!(backdrop && glassWork), "a Group cannot be both backdrop and glass");
        const bool childShadow = hasShadow(*child);
        const bool childContent = hasContentBlur(*child);
        const Rect surface = isolateSurface(*child, pixelRatio);
        const int iw = isolatePixelSizeFor(*child, surface.size.x, pixelRatio);
        const int ih = isolatePixelSizeFor(*child, surface.size.y, pixelRatio);
        gpu::FrameTarget* ft = targets_.acquire(device_, iw, ih);
        if (ft && ft->native()) {
          iso.target = ft;
          iso.iw = iw;
          iso.ih = ih;
          const float isoU1 = static_cast<float>(iw) / static_cast<float>(std::max(1, ft->width()));
          const float isoV1 =
            static_cast<float>(ih) / static_cast<float>(std::max(1, ft->height()));
          auto content = cloneGroup(*child);
          content->params.opacity = 1.0f;
          content->params.isolate = false;
          clearBackdropParams(content->params);
          clearShadowParams(content->params);
          content->params.transform = Mat4::identity();
          if (backdrop) {
            dropBackdropPills(*content);
          }
          if (glassWork) {
            LensPill pills[kMaxLensPills];
            const int n = collectLensPills(*child, pills);
            stats_.glassPillCount += static_cast<unsigned>(n);
            stripGlassForIsolate(*content);
          }
          if (!hasClip(content->params) && surface.size.x > 0.f && surface.size.y > 0.f) {
            content->params.clip = surface;
          }
          const Mat4 localProj = Mat4::orthoYDown(0, 0, surface.size.x, surface.size.y);
          // Content uniformly scaled by pr, so pr == iw/w up to rounding.
          const float localPr =
            surface.size.x > 0.f ? static_cast<float>(iw) / surface.size.x : 1.f;
          iso.localPr = localPr;
          iso.localProj = localProj;
          const Rect dest = transformRect(extra * child->params.transform, surface);
          float u0 = 0.f;
          float v0 = 0.f;
          float u1 = 1.f;
          float v1 = 1.f;
          if (logicalSize.x > 0.f && logicalSize.y > 0.f) {
            u0 = dest.origin.x / logicalSize.x;
            v0 = dest.origin.y / logicalSize.y;
            u1 = (dest.origin.x + dest.size.x) / logicalSize.x;
            v1 = (dest.origin.y + dest.size.y) / logicalSize.y;
          }
          if (glassWork) {
            iso.lens = lensOf(*child);
            LensPill gpills[kMaxLensPills];
            const int gn = collectLensPills(*child, gpills);
            for (int i = 0; i < gn; ++i) {
              gpills[i].rect.origin.x -= surface.origin.x;
              gpills[i].rect.origin.y -= surface.origin.y;
            }
            iso.glassUniforms =
              makeGlassUniforms(iso.lens, gpills, gn, iw, ih, localPr, u0, v0, u1, v1);
            iso.pillCount = gn;
            iso.du0 = u0;
            iso.dv0 = v0;
            iso.du1 = u1;
            iso.dv1 = v1;
          } else if (backdrop) {
            BackdropPill pills[kMaxBackdropPills];
            const int n = collectBackdropPills(*child, pills);
            for (int i = 0; i < n; ++i) {
              pills[i].rect.origin.x -= surface.origin.x;
              pills[i].rect.origin.y -= surface.origin.y;
            }
            const float sigma = snapBackdropSigma(child->params.backdropBlur);
            iso.plate = makePlate(
              0.f,
              0.f,
              surface.size.x,
              surface.size.y,
              u0,
              v0,
              u1,
              v1,
              sigma,
              child->params.backdropFlat,
              pills,
              n
            );
          }
          iso.content = std::make_unique<DrawList>(buildDrawList(
            *content,
            localProj,
            iw,
            ih,
            ft->native(),
            localPr,
            surface.size,
            Mat4::translate(-surface.origin.x, -surface.origin.y)
          ));
          iso.contentBlur = childContent;
          iso.contentSigma = snapContentSigma(child->params.contentBlur) * localPr * 0.5f;
          ++stats_.isolateCount;
          if (childShadow && child->params.shadow.has_value()) {
            const ShadowBlur& sb = *child->params.shadow;
            const Vec4 tint = premulLinear(sb.color);
            iso.shadow = true;
            iso.shadowSigma = snapShadowSigma(sb.sigma) * localPr * 0.5f;
            iso.shadowBlit.rect[0] = dest.origin.x + sb.offset.x;
            iso.shadowBlit.rect[1] = dest.origin.y + sb.offset.y;
            iso.shadowBlit.rect[2] = dest.size.x;
            iso.shadowBlit.rect[3] = dest.size.y;
            iso.shadowBlit.uv[0] = 0.f;
            iso.shadowBlit.uv[1] = 0.f;
            iso.shadowBlit.uv[2] = isoU1;
            iso.shadowBlit.uv[3] = isoV1;
            iso.shadowBlit.extra[0] = tint.x;
            iso.shadowBlit.extra[1] = tint.y;
            iso.shadowBlit.extra[2] = tint.z;
            iso.shadowBlit.extra[3] = tint.w;
          }
          iso.composite.rect[0] = dest.origin.x;
          iso.composite.rect[1] = dest.origin.y;
          iso.composite.rect[2] = dest.size.x;
          iso.composite.rect[3] = dest.size.y;
          iso.composite.uv[0] = 0.f;
          iso.composite.uv[1] = 0.f;
          iso.composite.uv[2] = isoU1;
          iso.composite.uv[3] = isoV1;
          iso.composite.extra[0] = child->params.opacity;
          iso.composite.extra[1] = child->params.opacity;
          iso.composite.extra[2] = child->params.opacity;
          iso.composite.extra[3] = child->params.opacity;
          iso.warp = isolateWarp(child->params, extra * child->params.transform, surface);
          iso.fade = unitFade(child->params.fade, surface);
        }
        list.cmds.push_back(DrawList::IsolateAt{list.isolates.size()});
        list.isolates.push_back(std::move(iso));
        activeBlend = g.params.blend;
        return;
      }
      flushActive(activeBlend);
      self(self, *child, extra * child->params.transform, clip);
      activeBlend = g.params.blend;
      scissorFor(clip);
    });
    flushActive(activeBlend);
    scissorFor(parentClip);
  };
  emitTree(emitTree, group, extraRoot, {});
  return list;
}

void Renderer::submitList(gpu::CommandEncoder& encoder, const DrawList& list, gpu::LoadOp load) {
  gpu::PassDesc passDesc;
  passDesc.nativeColor = list.nativeColor;
  passDesc.load = load;
  passDesc.clear = {0, 0, 0, list.nativeColor ? 0.f : 1.f};
  passDesc.viewportW = list.viewportW;
  passDesc.viewportH = list.viewportH;
  gpu::Pass pass = encoder.beginPass(passDesc);
  setProjection(pass, list.projection);

  const int viewportW = list.viewportW;
  const int viewportH = list.viewportH;
  void* const nativeColor = list.nativeColor;
  const Mat4& projection = list.projection;
  const auto scissorFor = [&](const ClipState& clip) {
    const int vw = std::max(0, viewportW);
    const int vh = std::max(0, viewportH);
    if (!clip.active || vw <= 0 || vh <= 0 || clip.rect.size.x <= 0.f || clip.rect.size.y <= 0.f) {
      pass.setScissor(0, 0, static_cast<std::uint32_t>(vw), static_cast<std::uint32_t>(vh));
      return;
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
    pass.setScissor(
      static_cast<std::uint32_t>(x),
      static_cast<std::uint32_t>(y),
      static_cast<std::uint32_t>(w),
      static_cast<std::uint32_t>(h)
    );
  };

  const auto resumePass = [&]() {
    passDesc.load = gpu::LoadOp::Load;
    passDesc.nativeColor = nativeColor;
    pass = encoder.beginPass(passDesc);
    setProjection(pass, projection);
  };

  bool glassFrozen = false;
  const auto freezeGlassSrc = [&]() -> void* {
    const int hw = std::max(1, viewportW / 2);
    const int hh = std::max(1, viewportH / 2);
    if (!targets_.ensure(device_, targets_.glassSrc, {hw, hh})) {
      return nullptr;
    }
    if (!nativeColor && encoder.copyColorTo(targets_.glassSrc)) {
      return targets_.glassSrc.native();
    }
    void* src = nativeColor ? nativeColor : device_.colorNative();
    if (!src) {
      return nullptr;
    }
    blitTexture(
      encoder,
      pipes_,
      device_.nativeSampler(),
      stats_,
      targets_.glassSrc.native(),
      hw,
      hh,
      src,
      0.f,
      0.f,
      static_cast<float>(hw),
      static_cast<float>(hh),
      0.f,
      0.f,
      1.f,
      1.f,
      1.f,
      1.f,
      1.f,
      1.f
    );
    return targets_.glassSrc.native();
  };

  const auto submitIsolate = [&](const DrawList::Isolate& iso) {
    pass.end();
    void* backdropTex = nullptr;
    if (iso.snapshot) {
      backdropTex = snapshotBackdrop(
        encoder,
        pipes_,
        device_.nativeSampler(),
        device_,
        targets_,
        viewportW,
        viewportH,
        nativeColor,
        stats_
      );
    } else if (iso.backdrop) {
      backdropTex = targets_.backdrop.native();
    }
    if (iso.glass && !glassFrozen && freezeGlassSrc()) {
      glassFrozen = true;
    }
    gpu::FrameTarget* ft = iso.target;
    if (!ft || !iso.content) {
      resumePass();
      scissorFor(iso.resumeClip);
      return;
    }
    if (iso.glass) {
      void* glassTex = targets_.glassSrc.native();
      encodeGlassPlate(
        encoder,
        pipes_,
        device_.nativeSampler(),
        device_,
        targets_,
        stats_,
        &stats_,
        iso.lens,
        iso.glassUniforms,
        iso.pillCount,
        glassTex,
        ft->native(),
        iso.iw,
        iso.ih,
        iso.localPr,
        iso.localProj,
        iso.du0,
        iso.dv0,
        iso.du1,
        iso.dv1
      );
      submitList(encoder, *iso.content, glassTex ? gpu::LoadOp::Load : gpu::LoadOp::Clear);
    } else if (iso.backdrop && backdropTex) {
      gpu::PassDesc plate;
      plate.nativeColor = ft->native();
      plate.load = gpu::LoadOp::Clear;
      plate.clear = {0, 0, 0, 0};
      plate.viewportW = iso.iw;
      plate.viewportH = iso.ih;
      gpu::Pass gp = encoder.beginPass(plate);
      setProjection(gp, iso.localProj);
      gp.setPipeline(pipes_.blur.native() ? pipes_.blur : pipes_.blitLinear);
      gp.setBytes(0, &iso.plate, sizeof(iso.plate));
      gp.setFragmentBytes(0, &iso.plate, sizeof(iso.plate));
      gp.setFragmentTexture(0, backdropTex);
      gp.setFragmentSampler(0, device_.nativeSampler());
      gp.draw(6, 1, 0, 0);
      stats_.draws += 1;
      gp.end();
      submitList(encoder, *iso.content, gpu::LoadOp::Load);
    } else {
      submitList(encoder, *iso.content, gpu::LoadOp::Clear);
      if (iso.contentBlur) {
        if (iso.contentSigma > 0.01f && pipes_.blur1d.native()) {
          void* blurred = blurGlass(
            encoder,
            pipes_,
            device_.nativeSampler(),
            device_,
            targets_,
            ft->native(),
            iso.iw,
            iso.ih,
            0.f,
            0.f,
            1.f,
            1.f,
            iso.contentSigma,
            &stats_
          );
          if (blurred) {
            blitTexture(
              encoder,
              pipes_,
              device_.nativeSampler(),
              stats_,
              ft->native(),
              iso.iw,
              iso.ih,
              blurred,
              0.f,
              0.f,
              static_cast<float>(iso.iw),
              static_cast<float>(iso.ih),
              0.f,
              0.f,
              1.f,
              1.f,
              1.f,
              1.f,
              1.f,
              1.f
            );
          }
        }
        ++stats_.contentBlurCount;
      }
    }
    // Shadow blur begins its own passes: run it while the main
    // pass is still ended (before resumePass). Drawing stays after.
    void* shadowTex = ft->native();
    if (iso.shadow && iso.shadowSigma > 0.01f && pipes_.blur1d.native()) {
      void* blurred = blurGlass(
        encoder,
        pipes_,
        device_.nativeSampler(),
        device_,
        targets_,
        ft->native(),
        iso.iw,
        iso.ih,
        0.f,
        0.f,
        1.f,
        1.f,
        iso.shadowSigma,
        &stats_
      );
      if (blurred) {
        shadowTex = blurred;
      }
    }
    resumePass();
    scissorFor(iso.resumeClip);
    if (iso.shadow) {
      pass.setPipeline(pipes_.blitLinear);
      pass.setBytes(0, &iso.shadowBlit, sizeof(iso.shadowBlit));
      pass.setFragmentTexture(0, shadowTex);
      pass.setFragmentSampler(0, device_.nativeSampler());
      pass.draw(6, 1, 0, 0);
      stats_.draws += 1;
      stats_.instances += 1;
      ++stats_.shadowPassCount;
    }
    drawIsolate(
      pass, pipes_, device_.nativeSampler(), stats_, ft->native(), iso.composite, iso.warp, iso.fade
    );
  };

  for (const DrawList::Cmd& cmd : list.cmds) {
    if (const auto* run = std::get_if<DrawList::Run>(&cmd)) {
      const void* data = nullptr;
      switch (run->kind) {
        case RunKind::Solid:
          data = list.solid.data() + run->first;
          break;
        case RunKind::Rounded:
          data = list.rounded.data() + run->first;
          break;
        case RunKind::Gradient:
          data = list.gradient.data() + run->first;
          break;
        case RunKind::Blit:
        case RunKind::Glyph:
          data = list.blit.data() + run->first;
          break;
      }
      drawRun(
        pass,
        pipes_,
        device_.nativeSampler(),
        stats_,
        run->kind,
        run->blend,
        run->texture,
        data,
        run->count
      );
    } else if (const auto* scissor = std::get_if<DrawList::Scissor>(&cmd)) {
      scissorFor(scissor->clip);
    } else if (std::holds_alternative<DrawList::GlassRun>(cmd)) {
      glassFrozen = false;
    } else if (const auto* at = std::get_if<DrawList::IsolateAt>(&cmd)) {
      submitIsolate(list.isolates[at->index]);
    }
  }
  pass.end();
}

namespace {

// Take the larger ratio on aspect mismatch so isolates never undersample an axis.
float targetPixelRatio(const Scene& scene, int targetW, int targetH, int rotation) {
  const bool swapped = (rotation == 90 || rotation == 270);
  const float logicalW = swapped ? scene.logicalSize.y : scene.logicalSize.x;
  const float logicalH = swapped ? scene.logicalSize.x : scene.logicalSize.y;
  const float prW = logicalW > 0.f ? static_cast<float>(targetW) / logicalW : 1.f;
  const float prH = logicalH > 0.f ? static_cast<float>(targetH) / logicalH : 1.f;
  return std::max(prW > 0.f ? prW : 1.f, prH > 0.f ? prH : 1.f);
}

}  // namespace

Renderer::FrameKey Renderer::frameKey(const Scene& scene, int targetW, int targetH) {
  FrameKey k;
  k.pixelRatio = targetPixelRatio(scene, targetW, targetH, device_.presentRotationDegrees());
  if (!hashCache_) {
    hashCache_ = std::make_unique<SceneHashCache>();
  }
  bool hasForeign = false;
  bool has3D = false;
  k.hash = hashSceneStructure(scene, k.pixelRatio, *hashCache_, &k.origin, &hasForeign, &has3D);
  k.reusable = !hasForeign && !has3D;
  k.logical = scene.logicalSize;
  k.prBucket = k.pixelRatio > 0.f ? std::floor(k.pixelRatio * 32.f + 0.5f) / 32.f : 1.f;
  k.tiles = static_cast<unsigned>(coarseTileCount(scene.logicalSize, k.pixelRatio));
  return k;
}

bool Renderer::repeats(const FrameKey& k) const {
  return hasLast_ && k.reusable && k.hash == lastHash_ && k.origin.x == lastOrigin.x &&
         k.origin.y == lastOrigin.y && k.logical.x == lastLogical.x &&
         k.logical.y == lastLogical.y && k.prBucket == lastPrBucket_ &&
         warmup_ >= kWarmupSubmitFrames;
}

void Renderer::skipRepeat(const FrameKey& k, std::chrono::steady_clock::time_point t0) {
  stats_ = Stats{};
  stats_.reuseHits = 1;
  stats_.reuseMisses = 0;
  stats_.tileCount = k.tiles;
  stats_.dirtyTiles = 0;
  stats_.encodeMs =
    std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

// Encodes and submits unconditionally: a caller holding a drawable must
// present it, so the repeat check happens before acquiring one.
void Renderer::drawInto(
  const Scene& scene,
  int targetW,
  int targetH,
  void* nativeColor,
  const gpu::Drawable* drawable,
  const FrameKey& key,
  std::chrono::steady_clock::time_point t0
) {
  stats_ = Stats{};
  if (!pipes_.ensure(device_)) {
    return;
  }
  if (targetW <= 0 || targetH <= 0) {
    return;
  }
  if (key.reusable) {
    lastHash_ = key.hash;
    lastOrigin = key.origin;
    lastLogical = key.logical;
    lastPrBucket_ = key.prBucket;
    hasLast_ = true;
  } else {
    hasLast_ = false;
  }
  stats_.reuseHits = 0;
  stats_.reuseMisses = 1;
  stats_.tileCount = key.tiles;
  stats_.dirtyTiles = key.tiles;
  if (warmup_ < kWarmupSubmitFrames) {
    ++warmup_;
  }
  textures_.setImages(scene.images);
  targets_.nextFrame(device_);
  Group root = merge(scene.root, &stats_);
  const auto prefetch = [this](auto& self, const Group& g) -> void {
    for (const Shape& s : g.shapes) {
      if (const auto* b = std::get_if<Blit>(&s)) {
        textures_.get(b->matter.imageId);
      }
    }
    for (const auto& child : g.children) {
      if (child) {
        self(self, *child);
      }
    }
  };
  prefetch(prefetch, root);
  gpu::CommandEncoder encoder = device_.encoder();
  const int rotation = device_.presentRotationDegrees();
  const Mat4 proj =
    presentProjection(Mat4::orthoYDown(0, 0, scene.logicalSize.x, scene.logicalSize.y), rotation);
  const DrawList list =
    buildDrawList(root, proj, targetW, targetH, nativeColor, key.pixelRatio, scene.logicalSize);
  submitList(encoder, list, gpu::LoadOp::Clear);
  if (drawable) {
    encoder.present(*drawable);
  }
  encoder.submit(device_.queue());
  stats_.gpuMs = device_.lastGpuMs();
  stats_.encodeMs =
    std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void Renderer::draw(const Scene& scene) {
  const auto t0 = std::chrono::steady_clock::now();
  // Decide on the size the next drawable will have: a drawable acquired
  // and never presented starves the swapchain (Metal blocks the next
  // acquire for its 1 s timeout; Vulkan leaves a fence unsignaled).
  const gpu::Extent size = device_.drawableSize();
  std::optional<FrameKey> predicted;
  if (size.width > 0 && size.height > 0) {
    predicted = frameKey(scene, size.width, size.height);
    if (repeats(*predicted)) {
      skipRepeat(*predicted, t0);
      return;
    }
  }
  const auto a0 = std::chrono::steady_clock::now();
  auto drawable = device_.nextDrawable();
  const float acquireMs =
    std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - a0).count();
  if (!drawable.ok()) {
    stats_ = Stats{};
    stats_.acquireMs = acquireMs;
    return;
  }
  const int w = drawable->width();
  const int h = drawable->height();
  const FrameKey key =
    predicted && size.width == w && size.height == h ? *predicted : frameKey(scene, w, h);
  drawInto(scene, w, h, nullptr, &drawable.value(), key, t0);
  stats_.acquireMs = acquireMs;
}

// Never skips a repeat: the target may be fresh, so it holds no earlier frame.
void Renderer::drawToTarget(const Scene& scene, gpu::FrameTarget& target) {
  const auto t0 = std::chrono::steady_clock::now();
  const FrameKey key = frameKey(scene, target.width(), target.height());
  drawInto(scene, target.width(), target.height(), target.native(), nullptr, key, t0);
}

}  // namespace glim::paint
