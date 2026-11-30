#pragma once

// The desktop's colors and sizes, in one place.

#include <cstdint>

namespace glim::classic {

struct Look {
  static constexpr float kMenuBarH = 22.0f;
  static constexpr float kTitleBarH = 22.0f;
  static constexpr std::uint32_t kInk = 0x1d1d1fffu;
  static constexpr std::uint32_t kInkSoft = 0x4a4a4fffu;
  static constexpr std::uint32_t kFocusRing = 0x6aa7e8ffu;
  // Shelf tilt: the far edge leans away by kShelfTilt degrees, seen
  // from kShelfPerspective px.
  static constexpr float kShelfTilt = 64.0f;
  static constexpr float kShelfPerspective = 420.0f;
  static constexpr float kShelfDepth = 96.0f;
  static constexpr std::uint32_t kGelRed = 0xf2524affu;
  static constexpr std::uint32_t kGelAmber = 0xf5b83dffu;
  static constexpr std::uint32_t kGelGreen = 0x5ec34cffu;
  static constexpr std::uint32_t kGelBlue = 0x3a8ef0ffu;
};

}  // namespace glim::classic
