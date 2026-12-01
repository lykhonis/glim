#pragma once

#ifndef GLIM_SOFTWARE
#define GLIM_SOFTWARE 0
#endif
#ifndef GLIM_EMBED
#define GLIM_EMBED 0
#endif

#if !GLIM_SOFTWARE
#include <glim/gpu/Device.h>
#include <glim/paint/TargetSlots.h>
#endif
#if GLIM_EMBED
#include <glim/paint/FramePacket.h>
#else
#include <glim/paint/Reuse.h>
#include <glim/paint/Scene.h>
#endif

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace glim::paint {

struct SceneHashCache;
struct DrawList;

class Renderer {
 public:
#if GLIM_SOFTWARE
  Renderer(std::uint8_t* rgba, int width, int height);
  void setTarget(std::uint8_t* rgba, int width, int height);
#else
  explicit Renderer(gpu::Device& device);
#endif
  Renderer(const Renderer&) = delete;
  Renderer& operator=(const Renderer&) = delete;
  ~Renderer();

#if GLIM_EMBED
  void submit(const FramePacket& packet);
#else
  // False when no drawable came (the layer timed out, the window is gone):
  // nothing reached the screen, so the frame must be drawn again.
  bool draw(const Scene& scene);
#if !GLIM_SOFTWARE
  void drawToTarget(const Scene& scene, gpu::FrameTarget& target);
#endif
#endif
  Stats stats() const;

#if !GLIM_SOFTWARE
 public:
  struct SolidInstance {
    float rect[4];
    float color[4];
  };
  struct RoundedInstance {
    float rect[4];
    float radii[4];
    float color[4];
    float extra[4];
  };
  struct BlitInstance {
    float rect[4];
    float uv[4];
    float extra[4];
  };
  struct WarpInstance {
    float h[12];
    float uv[4];
    float extra[4];
    float fade[4];    // AlphaRamp origin, step
    float alphas[4];  // AlphaRamp fromAlpha, toAlpha
  };
  struct GradientInstance {
    float rect[4];
    float grad[4];
    float misc[4];
    float colors[32];
    float offsets[8];
    // A span leaves these zero. A shape sets shape[1] = 1: rect is a
    // rounded rect with radii (lt, rt, lb, rb), stroked when shape[0] > 0.
    float radii[4];
    float shape[4];
  };
  struct Pipelines {
    bool ensure(gpu::Device& device);
    gpu::Pipeline solid{};
    gpu::Pipeline rounded{};
    gpu::Pipeline blit{};
    gpu::Pipeline blitLinear{};
    gpu::Pipeline glyph{};
    gpu::Pipeline blur{};
    gpu::Pipeline blur1d{};
    gpu::Pipeline glass{};
    gpu::Pipeline gradient{};
    gpu::Pipeline warp{};
    gpu::Pipeline solidPlus{};
    gpu::Pipeline roundedPlus{};
    gpu::Pipeline blitPlus{};
    gpu::Pipeline glyphPlus{};
    gpu::Pipeline gradientPlus{};
    bool ready_ = false;
  };
  struct TextureCache {
    explicit TextureCache(gpu::Device& device) : device_(device) {}
    void setImages(const ImageStore& images);
    void* get(std::uint32_t imageId);
    gpu::Device& device_;
    std::optional<std::reference_wrapper<const ImageStore>> images_;
    std::vector<gpu::Texture> textures_;
    std::vector<bool> imported_;
    std::vector<bool> failed_;
    std::uint64_t uploadedBytes = 0;
    std::uint64_t importedBytes = 0;
  };
  struct Batch {
    void clearAll();
    void flushSolid(
      gpu::Pass& pass, const Pipelines& pipes, Stats& stats, Blend blend = Blend::SrcOver
    );
    void flushRounded(
      gpu::Pass& pass, const Pipelines& pipes, Stats& stats, Blend blend = Blend::SrcOver
    );
    void flushGradient(
      gpu::Pass& pass, const Pipelines& pipes, Stats& stats, Blend blend = Blend::SrcOver
    );
    void flushBlit(
      gpu::Pass& pass,
      const Pipelines& pipes,
      void* sampler,
      Stats& stats,
      Blend blend = Blend::SrcOver
    );
    void flushGlyph(
      gpu::Pass& pass,
      const Pipelines& pipes,
      void* sampler,
      Stats& stats,
      Blend blend = Blend::SrcOver
    );
    void flushAll(
      gpu::Pass& pass,
      const Pipelines& pipes,
      void* sampler,
      Stats& stats,
      Blend blend = Blend::SrcOver
    );
    std::vector<SolidInstance> solid;
    std::vector<RoundedInstance> rounded;
    std::vector<GradientInstance> gradient;
    std::vector<BlitInstance> blit;
    void* blitTex = nullptr;
    std::vector<BlitInstance> glyph;
    void* glyphTex = nullptr;
  };
  // Offscreen targets: isolates' from a pool (TargetSlots decides which
  // and when they go), and the glass and backdrop ones by size.
  struct TargetPool {
    gpu::FrameTarget* acquire(gpu::Device& device, int w, int h);
    // Starts a frame: frees the targets the pool stopped using and those
    // replaced during the last frame, which that frame's commands used.
    void nextFrame(gpu::Device& device);
    std::uint64_t bytes() const;
    // Makes `target` desc's size; the one it held is freed at the next
    // frame. False, holding the old one, when the device cannot.
    bool ensure(gpu::Device& device, gpu::FrameTarget& target, gpu::FrameTargetDesc desc);
    // Makes `target` at least desc's size, keeping a larger one, so draws
    // into parts of it of different sizes share one texture. Sizes are
    // powers of two: a texel's uv then scales exactly with the size, so
    // a draw samples the same whatever the target has grown to (lavapipe
    // rounds bilinear weights from u * width).
    bool grow(gpu::Device& device, gpu::FrameTarget& target, gpu::FrameTargetDesc desc);
    gpu::FrameTarget backdrop;
    gpu::FrameTarget glassSrc;
    gpu::FrameTarget glassBlurTmp;
    gpu::FrameTarget glassBlur;
    TargetSlots slots;
    // By slot. A deque: nested isolates hold a target while inner ones
    // acquire more, so growth must not move handed-out targets.
    std::deque<gpu::FrameTarget> pooled;
    std::vector<gpu::FrameTarget> retired;
  };

 private:
#if GLIM_EMBED
  void submitLayer(
    gpu::CommandEncoder& encoder,
    const std::vector<Quad>& quads,
    const std::vector<BlitQuad>& blits,
    const std::vector<GradientQuad>& gradients,
    const std::vector<Isolate>& isolates,
    const Mat4& projection,
    int viewportW,
    int viewportH,
    void* nativeColor,
    gpu::LoadOp load
  );
#else
  // Encodes a merged Group into one pass's DrawList, with no GPU calls;
  // isolates nest their content's list.
  DrawList buildDrawList(
    const Group& group,
    const Mat4& projection,
    int viewportW,
    int viewportH,
    void* nativeColor,
    float pixelRatio,
    Vec2 logicalSize,
    const Mat4& extra = Mat4::identity()
  );
  void submitList(gpu::CommandEncoder& encoder, const DrawList& list, gpu::LoadOp load);
  // The repeat key of a frame, and the ratio and tiles it draws at.
  struct Frame {
    FrameKey key;
    float pixelRatio = 1.f;
    unsigned tiles = 0;
  };
  Frame frameFor(const Scene& scene, int targetW, int targetH);
  void skipRepeat(const Frame& frame, std::chrono::steady_clock::time_point t0);
  void drawInto(
    const Scene& scene,
    int targetW,
    int targetH,
    void* nativeColor,
    const gpu::Drawable* drawable,
    const Frame& frame,
    std::chrono::steady_clock::time_point t0
  );
#endif
  gpu::Device& device_;
  Pipelines pipes_;
  TargetPool targets_;
  TextureCache textures_;
  Batch batch_;
#if !GLIM_EMBED
  RepeatGate repeat_;
  std::unique_ptr<SceneHashCache> hashCache_;
#endif
#else
  std::uint8_t* rgba_ = nullptr;
  int width_ = 0;
  int height_ = 0;
#endif
  Stats stats_{};
};

}  // namespace glim::paint
