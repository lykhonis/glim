#include <glim/paint/Renderer.h>

#include "../Strip.h"
#include "DrawList.h"
#include "Isolates.h"

#include <algorithm>
#include <cstddef>
#include <iostream>

namespace glim::paint {
namespace {

gpu::SampleFormat toGpu(SampleFormat f) {
  return f == SampleFormat::Bgra8Unorm ? gpu::SampleFormat::Bgra8Unorm
                                       : gpu::SampleFormat::Rgba8Unorm;
}

}  // namespace

std::uint64_t rgbaBytes(int width, int height) {
  return static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) * 4ull;
}

// Released ids never come back, so their textures free here.
void Renderer::TextureCache::setImages(const ImageStore& images) {
  images_ = std::cref(images);
  for (std::size_t id = 1; id < textures_.size(); ++id) {
    gpu::Texture& tex = textures_[id];
    if (!tex.native() || images.get(static_cast<std::uint32_t>(id))) {
      continue;
    }
    (imported_[id] ? importedBytes : uploadedBytes) -= rgbaBytes(tex.width(), tex.height());
    device_.destroyTexture(tex);
  }
}

void* Renderer::TextureCache::get(std::uint32_t imageId) {
  if (!images_ || imageId == 0) {
    return nullptr;
  }
  if (imageId >= textures_.size()) {
    textures_.resize(imageId + 1);
    imported_.resize(imageId + 1);
    failed_.resize(imageId + 1);
  }
  if (failed_[imageId]) {
    return nullptr;
  }
  gpu::Texture& tex = textures_[imageId];
  if (tex.native()) {
    return tex.native();
  }
  auto img = images_->get().get(imageId);
  if (!img) {
    return nullptr;
  }
  const StoredImage& im = img->get();
  if (im.native && im.nativeKind == NativeKind::Texture) {
    return im.native;
  }
  if (im.native) {
    auto imported = device_.importSurface(im.native, im.width, im.height, toGpu(im.format));
    if (!imported.ok()) {
      failed_[imageId] = true;
      std::cerr << "glim: image " << imageId << " import failed: " << imported.message()
                << std::endl;
      return nullptr;
    }
    tex = std::move(imported.value());
    imported_[imageId] = true;
    importedBytes += rgbaBytes(im.width, im.height);
    return tex.native();
  }
  if (im.rgba.empty()) {
    return nullptr;
  }
  auto created = device_.createTexture({im.width, im.height});
  if (!created.ok()) {
    return nullptr;
  }
  tex = std::move(created.value());
  device_.writeTexture(tex, im.rgba.data(), im.rgba.size());
  uploadedBytes += rgbaBytes(im.width, im.height);
  return tex.native();
}

Renderer::GradientInstance gradientInstance(const GradientQuad& q) {
  Renderer::GradientInstance inst{};
  inst.rect[0] = q.x;
  inst.rect[1] = q.y;
  inst.rect[2] = q.w;
  inst.rect[3] = q.h;
  inst.grad[0] = q.p0x;
  inst.grad[1] = q.p0y;
  inst.grad[2] = q.p1x;
  inst.grad[3] = q.p1y;
  inst.misc[0] = static_cast<float>(q.kind);
  inst.misc[1] = q.radius;
  inst.misc[2] = q.coverage;
  inst.misc[3] = static_cast<float>(q.stopCount);
  for (int i = 0; i < q.stopCount && i < kMaxGradientStops; ++i) {
    inst.colors[i * 4 + 0] = q.r[i];
    inst.colors[i * 4 + 1] = q.g[i];
    inst.colors[i * 4 + 2] = q.b[i];
    inst.colors[i * 4 + 3] = q.a[i];
    inst.offsets[i] = q.offsets[i];
  }
  return inst;
}

std::optional<Renderer::GradientInstance> roundedGradientInstance(
  const Rect& rect, Radius radius, float strokeWidth, const Matter& matter
) {
  const std::optional<GradientQuad> q =
    gradientQuad(rect.origin.x, rect.origin.y, rect.size.x, rect.size.y, 1.f, matter);
  if (!q) {
    return std::nullopt;
  }
  Renderer::GradientInstance inst = gradientInstance(*q);
  const Radius r = clampRadius(rect, radius);
  inst.radii[0] = r.lt;
  inst.radii[1] = r.rt;
  inst.radii[2] = r.lb;
  inst.radii[3] = r.rb;
  inst.shape[0] = strokeWidth;
  inst.shape[1] = 1.f;
  return inst;
}

void Renderer::Batch::clearAll() {
  solid.clear();
  rounded.clear();
  gradient.clear();
  blit.clear();
  blitTex = nullptr;
  glyph.clear();
  glyphTex = nullptr;
}

namespace {

template <class Instance>
void drawChunks(
  gpu::Pass& pass, Stats& stats, const Instance* data, std::size_t count, bool fragmentBytes
) {
  // 4 KB chunks stay on the setBytes fast path; raise only with device validation.
  constexpr std::size_t kMax = 4096 / sizeof(Instance);
  std::size_t i = 0;
  while (i < count) {
    const std::size_t n = std::min(kMax, count - i);
    const std::uint64_t bytes = sizeof(Instance) * n;
    pass.setBytes(0, data + i, bytes);
    if (fragmentBytes) {
      pass.setFragmentBytes(0, data + i, bytes);
    }
    pass.draw(6, static_cast<std::uint32_t>(n), 0, 0);
    stats.draws += 1;
    stats.instances += static_cast<unsigned>(n);
    i += n;
  }
}

const gpu::Pipeline& pick(const gpu::Pipeline& base, const gpu::Pipeline& plus, Blend blend) {
  return (blend == Blend::Plus && plus.native()) ? plus : base;
}

}  // namespace

void drawRun(
  gpu::Pass& pass,
  const Renderer::Pipelines& pipes,
  void* sampler,
  Stats& stats,
  RunKind kind,
  Blend blend,
  void* texture,
  const void* instances,
  std::size_t count
) {
  if (count == 0) {
    return;
  }
  switch (kind) {
    case RunKind::Solid:
      pass.setPipeline(pick(pipes.solid, pipes.solidPlus, blend));
      drawChunks(pass, stats, static_cast<const Renderer::SolidInstance*>(instances), count, false);
      return;
    case RunKind::Rounded: {
      const gpu::Pipeline& pipe = pick(pipes.rounded, pipes.roundedPlus, blend);
      if (!pipe.native()) {
        return;
      }
      pass.setPipeline(pipe);
      drawChunks(
        pass, stats, static_cast<const Renderer::RoundedInstance*>(instances), count, true
      );
      return;
    }
    case RunKind::Gradient: {
      const gpu::Pipeline& pipe = pick(pipes.gradient, pipes.gradientPlus, blend);
      if (!pipe.native()) {
        return;
      }
      pass.setPipeline(pipe);
      drawChunks(
        pass, stats, static_cast<const Renderer::GradientInstance*>(instances), count, true
      );
      return;
    }
    case RunKind::Blit:
    case RunKind::Glyph:
      if (!texture) {
        return;
      }
      pass.setPipeline(
        kind == RunKind::Blit ? pick(pipes.blit, pipes.blitPlus, blend)
                              : pick(pipes.glyph, pipes.glyphPlus, blend)
      );
      pass.setFragmentTexture(0, texture);
      pass.setFragmentSampler(0, sampler);
      drawChunks(pass, stats, static_cast<const Renderer::BlitInstance*>(instances), count, false);
      return;
  }
}

void DrawList::take(RunKind kind, Blend blend, Renderer::Batch& batch) {
  const auto move = [&](auto& from, auto& arena, void* texture) {
    if (from.empty()) {
      return;
    }
    cmds.push_back(Run{
      .kind = kind,
      .blend = blend,
      .texture = texture,
      .first = static_cast<std::uint32_t>(arena.size()),
      .count = static_cast<std::uint32_t>(from.size()),
    });
    arena.insert(arena.end(), from.begin(), from.end());
    from.clear();
  };
  switch (kind) {
    case RunKind::Solid:
      move(batch.solid, solid, nullptr);
      return;
    case RunKind::Rounded:
      move(batch.rounded, rounded, nullptr);
      return;
    case RunKind::Gradient:
      move(batch.gradient, gradient, nullptr);
      return;
    case RunKind::Blit:
      move(batch.blit, blit, batch.blitTex);
      batch.blitTex = nullptr;
      return;
    case RunKind::Glyph:
      move(batch.glyph, blit, batch.glyphTex);
      batch.glyphTex = nullptr;
      return;
  }
}

void Renderer::Batch::flushSolid(
  gpu::Pass& pass, const Pipelines& pipes, Stats& stats, Blend blend
) {
  drawRun(pass, pipes, nullptr, stats, RunKind::Solid, blend, nullptr, solid.data(), solid.size());
  solid.clear();
}

void Renderer::Batch::flushRounded(
  gpu::Pass& pass, const Pipelines& pipes, Stats& stats, Blend blend
) {
  drawRun(
    pass, pipes, nullptr, stats, RunKind::Rounded, blend, nullptr, rounded.data(), rounded.size()
  );
  rounded.clear();
}

void Renderer::Batch::flushGradient(
  gpu::Pass& pass, const Pipelines& pipes, Stats& stats, Blend blend
) {
  drawRun(
    pass, pipes, nullptr, stats, RunKind::Gradient, blend, nullptr, gradient.data(), gradient.size()
  );
  gradient.clear();
}

void Renderer::Batch::flushBlit(
  gpu::Pass& pass, const Pipelines& pipes, void* sampler, Stats& stats, Blend blend
) {
  drawRun(pass, pipes, sampler, stats, RunKind::Blit, blend, blitTex, blit.data(), blit.size());
  blit.clear();
  blitTex = nullptr;
}

void Renderer::Batch::flushGlyph(
  gpu::Pass& pass, const Pipelines& pipes, void* sampler, Stats& stats, Blend blend
) {
  drawRun(pass, pipes, sampler, stats, RunKind::Glyph, blend, glyphTex, glyph.data(), glyph.size());
  glyph.clear();
  glyphTex = nullptr;
}

void Renderer::Batch::flushAll(
  gpu::Pass& pass, const Pipelines& pipes, void* sampler, Stats& stats, Blend blend
) {
  flushSolid(pass, pipes, stats, blend);
  flushRounded(pass, pipes, stats, blend);
  flushGradient(pass, pipes, stats, blend);
  flushBlit(pass, pipes, sampler, stats, blend);
  flushGlyph(pass, pipes, sampler, stats, blend);
}

}  // namespace glim::paint
