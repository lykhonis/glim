#pragma once

#include <glim/paint/Renderer.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "../Strip.h"
#include "Isolates.h"

namespace glim::paint {

enum class RunKind : std::uint8_t { Solid, Rounded, Gradient, Blit, Glyph };

// One pass of an encoded frame: what to draw, in order, with no GPU calls.
// Renderer::buildDrawList fills it from a merged Group; submitList replays
// it on an encoder. Instances live in typed arenas; a Run names a range of one.
struct DrawList {
  struct Run {
    RunKind kind = RunKind::Solid;
    Blend blend = Blend::SrcOver;
    void* texture = nullptr;
    std::uint32_t first = 0;
    std::uint32_t count = 0;
  };
  // Kept in logical units: submit maps it through the pass's projection.
  struct Scissor {
    ClipState clip;
  };
  // A glass Group that starts a new run of glass: the next one freezes
  // the destination again.
  struct GlassRun {};
  struct Isolate;
  struct IsolateAt {
    std::size_t index = 0;
  };
  using Cmd = std::variant<Run, Scissor, GlassRun, IsolateAt>;

  // Moves the batch's instances of `kind` into the arena as one Run.
  void take(RunKind kind, Blend blend, Renderer::Batch& batch);

  Mat4 projection = Mat4::identity();
  int viewportW = 0;
  int viewportH = 0;
  void* nativeColor = nullptr;
  std::vector<Cmd> cmds;
  std::vector<Renderer::SolidInstance> solid;
  std::vector<Renderer::RoundedInstance> rounded;
  std::vector<Renderer::GradientInstance> gradient;
  std::vector<Renderer::BlitInstance> blit;
  std::vector<Isolate> isolates;
};

// An isolate child: the pass ends, its content renders into `target`
// (after a backdrop plate or a glass plate), then blurs, and the pass
// resumes to composite it. What depends on GPU results (whether a
// snapshot or a freeze produced a texture) is decided at submit.
struct DrawList::Isolate {
  bool backdrop = false;
  // The first backdrop child of this pass snapshots the destination.
  bool snapshot = false;
  bool glass = false;
  ClipState resumeClip;
  // Null when no target could be had: the pass only resumes.
  gpu::FrameTarget* target = nullptr;
  int iw = 0;
  int ih = 0;
  float localPr = 1.f;
  Mat4 localProj = Mat4::identity();
  std::unique_ptr<DrawList> content;
  // Glass plate.
  Lens lens{};
  GlassUniforms glassUniforms{};
  int pillCount = 0;
  float du0 = 0.f;
  float dv0 = 0.f;
  float du1 = 1.f;
  float dv1 = 1.f;
  // Backdrop plate, frosted by backdropSigma target pixels.
  PlateInstance plate{};
  float backdropSigma = 0.f;
  // Content blur, in target pixels; 0 when the Group has none.
  bool contentBlur = false;
  float contentSigma = 0.f;
  // Shadow, cut from the content and drawn under it.
  bool shadow = false;
  float shadowSigma = 0.f;
  Renderer::BlitInstance shadowBlit{};
  Renderer::BlitInstance composite{};
  std::optional<Mat3> warp;
  AlphaRamp fade{};
};

// Draws `count` instances of one kind in 4 KB setBytes chunks, one draw each.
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
);

}  // namespace glim::paint
