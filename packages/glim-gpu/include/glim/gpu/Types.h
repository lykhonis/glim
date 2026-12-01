#pragma once

#include <cstdint>

namespace glim::gpu {

enum class Backend { Metal, Vulkan, WebGpu };

// The backend this build links, from GLIM_GPU: one per binary (K22).
#if defined(GLIM_GPU_METAL)
inline constexpr Backend kBuildBackend = Backend::Metal;
#elif defined(GLIM_GPU_VULKAN)
inline constexpr Backend kBuildBackend = Backend::Vulkan;
#elif defined(GLIM_GPU_WEBGPU)
inline constexpr Backend kBuildBackend = Backend::WebGpu;
#endif

using Handle = std::uint32_t;

// Shader slot convention, shared by every backend and the shader sources:
// buffers at bindings 0 (instances) and 1 (uniforms), fragment texture i at
// kTextureBinding + i, fragment sampler i at kSamplerBinding + i.
constexpr int kMaxFragmentTextures = 4;
constexpr int kMaxFragmentSamplers = 2;
constexpr int kTextureBinding = 2;
constexpr int kSamplerBinding = kTextureBinding + kMaxFragmentTextures;
constexpr int kBindingCount = kSamplerBinding + kMaxFragmentSamplers;

enum class ShaderStage { Vertex, Fragment };

enum class Blend { SrcOver, Plus };

enum class LoadOp { DontCare, Clear, Load };
enum class StoreOp { Store, DontCare };

enum class IndexType { U16, U32 };

enum class SampleFormat { Bgra8Unorm, Rgba8Unorm };

// One Linux dmabuf plane for importSurface. The producer keeps the fd
// (the import dups it); stride and offset in bytes; modifier 0 is linear.
struct DmaBuf {
  int fd = -1;
  std::uint32_t stride = 0;
  std::uint32_t offset = 0;
  std::uint64_t modifier = 0;
};

struct ColorClear {
  float rgba[4]{0, 0, 0, 0};
};

struct DeviceCreateInfo {
  Backend backend = Backend::Metal;
  // Metal: [0] CAMetalLayer*, [1] id<MTLDevice>
  // Vulkan Wayland: [0] wl_display*, [1] wl_surface*, [2] vsync (nullptr = off)
  // Vulkan Android: [0] ANativeWindow*, [1] unused, [2] vsync (nullptr = off)
  void* native[8]{};
};

struct BufferDesc {
  std::uint64_t size = 0;
  bool vertex = false;
  bool uniform = false;
  bool index = false;
};

struct TextureDesc {
  int width = 1;
  int height = 1;
};

struct FrameTargetDesc {
  int width = 1;
  int height = 1;
  bool mipmaps = false;
};

struct ShaderSource {
  ShaderStage stage = ShaderStage::Vertex;
  const char* code = nullptr;
  std::uint64_t size = 0;
};

struct PipelineDesc {
  Handle vertexShader = 0;
  Handle fragmentShader = 0;
  Blend blend = Blend::SrcOver;
};

struct BindingsDesc {
  Handle buffer = 0;
  std::uint32_t index = 0;
};

struct PassDesc {
  Handle color = 0;
  void* nativeColor = nullptr;  // MTLTexture / VkImage view; null = current drawable
  LoadOp load = LoadOp::Clear;
  StoreOp store = StoreOp::Store;
  ColorClear clear{};
  int viewportW = 0;
  int viewportH = 0;
};

}  // namespace glim::gpu
