#pragma once

#include <glim/gpu/Device.h>
#include <volk.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <deque>
#include <vector>
#if defined(VK_USE_PLATFORM_ANDROID_KHR)
#include <android/hardware_buffer.h>
#include <android/native_window.h>
#elif defined(VK_USE_PLATFORM_WAYLAND_KHR)
#include <wayland-client.h>
#endif
#if defined(__linux__) && !defined(__ANDROID__)
#define GLIM_VK_DMABUF 1
#endif

namespace glim::gpu {
namespace vulkan {

inline constexpr uint32_t kFrames = 2;

inline constexpr VkDeviceSize kRingBytes = 2 * 1024 * 1024;

inline VkDeviceSize alignUp64(VkDeviceSize v, VkDeviceSize a) {
  return a ? (v + a - 1) & ~(a - 1) : v;
}

inline VkBlendFactor dstFactor(Blend blend) {
  return blend == Blend::Plus ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
}

inline uint32_t findMemoryType(
  VkPhysicalDevice phys, uint32_t filter, VkMemoryPropertyFlags flags
) {
  VkPhysicalDeviceMemoryProperties props{};
  vkGetPhysicalDeviceMemoryProperties(phys, &props);
  for (uint32_t i = 0; i < props.memoryTypeCount; ++i) {
    if ((filter & (1u << i)) && (props.memoryTypes[i].propertyFlags & flags) == flags) {
      return i;
    }
  }
  return UINT32_MAX;
}

inline bool hasExtension(const std::vector<VkExtensionProperties>& ext, const char* name) {
  for (const auto& e : ext) {
    if (std::strcmp(e.extensionName, name) == 0) {
      return true;
    }
  }
  return false;
}

// Imported buffers belong to their producer between frames: acquire
// from the foreign queue before sampling (makes its writes visible),
// release back after the frame so it can write the next one.
inline void foreignOwnership(
  VkCommandBuffer cmd, VkImage image, uint32_t family, uint32_t foreign, bool acquire
) {
  VkImageMemoryBarrier b{};
  b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  b.srcAccessMask = 0;
  b.dstAccessMask = acquire ? VK_ACCESS_SHADER_READ_BIT : 0;
  b.oldLayout = acquire ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b.newLayout = acquire ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
  b.srcQueueFamilyIndex = acquire ? foreign : family;
  b.dstQueueFamilyIndex = acquire ? family : foreign;
  b.image = image;
  b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  b.subresourceRange.levelCount = 1;
  b.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(
    cmd,
    acquire ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
    acquire ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
    0,
    0,
    nullptr,
    0,
    nullptr,
    1,
    &b
  );
}

inline void imageBarrier(
  VkCommandBuffer cmd,
  VkImage image,
  VkImageLayout oldLayout,
  VkImageLayout newLayout,
  VkAccessFlags srcAccess,
  VkAccessFlags dstAccess,
  VkPipelineStageFlags srcStage,
  VkPipelineStageFlags dstStage
) {
  VkImageMemoryBarrier b{};
  b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  b.srcAccessMask = srcAccess;
  b.dstAccessMask = dstAccess;
  b.oldLayout = oldLayout;
  b.newLayout = newLayout;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  b.subresourceRange.levelCount = 1;
  b.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

struct GpuImage {
  VkImage image = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkFramebuffer framebuffer = VK_NULL_HANDLE;
  VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
  int width = 0;
  int height = 0;
  bool swapchain = false;
  bool borrowed = false;
  bool foreign = false;
};

struct GpuBuffer {
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkDeviceSize size = 0;
  void* mapped = nullptr;
};

struct ShaderRec {
  VkShaderModule module = VK_NULL_HANDLE;
};

struct PipelineRec {
  VkPipeline pipeline = VK_NULL_HANDLE;
};

struct Frame {
  VkFence inFlight = VK_NULL_HANDLE;
  VkSemaphore imageAvailable = VK_NULL_HANDLE;
  VkSemaphore renderFinished = VK_NULL_HANDLE;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkDescriptorPool descriptors = VK_NULL_HANDLE;
  VkDeviceSize ringOffset = 0;
  std::vector<GpuImage> retired;
};

}  // namespace vulkan

struct Device::Impl {
  std::function<void(PresentTiming)> onPresented;
#if defined(VK_USE_PLATFORM_ANDROID_KHR)
  ANativeWindow* androidWindow = nullptr;
#elif defined(VK_USE_PLATFORM_WAYLAND_KHR)
  wl_display* display = nullptr;
  wl_surface* wlSurface = nullptr;
#endif
  VkInstance instance = VK_NULL_HANDLE;
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  bool isHeadless = false;
  vulkan::GpuBuffer readStaging{};
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  VkQueue queue = VK_NULL_HANDLE;
  uint32_t queueFamily = 0;
  Queue queueWrapper;
  bool vsync = true;
  // Foreign buffers import: AHardwareBuffer on Android, dmabuf on Linux.
  bool haveImport = false;
  bool haveModifiers = false;
  uint32_t foreignFamily = VK_QUEUE_FAMILY_EXTERNAL;
  void foreignOwnership(VkCommandBuffer cmd, bool acquire) const {
    for (const vulkan::GpuImage& img : sampled) {
      if (img.foreign && img.image)
        vulkan::foreignOwnership(cmd, img.image, queueFamily, foreignFamily, acquire);
    }
  }

  // Linear working space end to end: surfaces are sRGB-encoded,
  // shaders output linear (instance colors arrive linearized,
  // sampled bytes linearize in-shader), hardware converts on write
  // and blends against a decoded destination. Offscreen targets
  // share the format, so readPixels hands back sRGB bytes directly.
  VkFormat format = VK_FORMAT_B8G8R8A8_SRGB;
  VkColorSpaceKHR colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
  VkExtent2D extent{1, 1};
  uint32_t wantedWidth = 0;
  uint32_t wantedHeight = 0;
  VkSurfaceTransformFlagBitsKHR preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
  VkSwapchainKHR swapchain = VK_NULL_HANDLE;
  std::vector<vulkan::GpuImage> swapImages;
  uint32_t imageIndex = 0;
  uint32_t frameIndex = 0;
  bool haveSwapchain = false;

  VkRenderPass rpClear = VK_NULL_HANDLE;
  VkRenderPass rpLoad = VK_NULL_HANDLE;
  VkRenderPass rpDontCare = VK_NULL_HANDLE;
  VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
  VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  vulkan::GpuImage dummyImage{};
  vulkan::GpuBuffer ring{};
  VkDeviceSize ringAlign = 256;
  VkCommandPool cmdPool = VK_NULL_HANDLE;
  VkCommandPool uploadPool = VK_NULL_HANDLE;
  vulkan::Frame frames[vulkan::kFrames]{};
  // Two timestamps per frame slot (begin, end); null when the queue
  // cannot time. Read after the slot's fence wait, so never blocks.
  VkQueryPool timestamps = VK_NULL_HANDLE;
  bool timed[vulkan::kFrames]{};
  float gpuMs = 0.f;

  void readGpuMs(uint32_t slot);
  void beginTimestamp(VkCommandBuffer cmd, uint32_t slot);
  void endTimestamp(VkCommandBuffer cmd, uint32_t slot);

  std::vector<vulkan::ShaderRec> shaders;
  std::vector<vulkan::PipelineRec> pipelines;
  std::vector<vulkan::GpuBuffer> buffers;
  // Deques: an open pass holds a pointer to its target, and images are
  // created mid-frame (nested isolates, uploads), so growth must not move
  // them.
  std::deque<vulkan::GpuImage> targets;
  std::deque<vulkan::GpuImage> sampled;
  Handle next = 1;

  VkPhysicalDeviceProperties props{};

  ~Impl() { destroy(); }

  void destroyImage(vulkan::GpuImage& img);
  // Frees `img` once the frame slot that last used it completes; clears it now.
  void retire(vulkan::GpuImage& img);
  vulkan::Frame& advanceFrame();

  void destroyBuffer(vulkan::GpuBuffer& buf);

  void destroySwapchain();

#if defined(VK_USE_PLATFORM_ANDROID_KHR)
  void bindAndroidWindow(ANativeWindow* window);

#endif
  void destroy();

  VkResult makeBuffer(
    VkDeviceSize size,
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags memFlags,
    vulkan::GpuBuffer& out
  );

  VkResult makeImage(
    int w,
    int h,
    VkImageUsageFlags usage,
    vulkan::GpuImage& out,
    bool sampled,
    VkFormat imgFormat = VK_FORMAT_UNDEFINED
  );

  VkRenderPass makeRenderPass(
    VkAttachmentLoadOp load, VkAttachmentStoreOp store, VkImageLayout initial
  );

  bool pickFormat();

  VkExtent2D chooseSwapchainExtent(const VkSurfaceCapabilitiesKHR& caps) const;

  VkResult recreateSwapchain();

  vulkan::GpuImage* imageFromView(void* view);
};

#if defined(VK_USE_PLATFORM_ANDROID_KHR)
std::vector<Device::Impl*>& androidDevices();
void androidUnregisterDevice(void* impl);
#endif

struct Pass::Impl {
  Device::Impl* device = nullptr;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  bool ended = false;
  vulkan::GpuImage* target = nullptr;
  std::vector<uint8_t> bytes0;
  std::vector<uint8_t> bytes1;
  void* fragmentViews[glim::gpu::kMaxFragmentTextures]{};
  void* fragmentSamplers[glim::gpu::kMaxFragmentSamplers]{};
  VkPipeline pipeline = VK_NULL_HANDLE;
};

struct CommandEncoder::Impl {
  Device::Impl* device = nullptr;
  uint32_t frame = 0;
  uint32_t imageIndex = 0;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  bool recording = false;
  bool presentQueued = false;
};

}  // namespace glim::gpu
