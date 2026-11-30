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
  static constexpr std::uint32_t kGelRed = 0xf2524affu;
  static constexpr std::uint32_t kGelAmber = 0xf5b83dffu;
  static constexpr std::uint32_t kGelGreen = 0x5ec34cffu;
  static constexpr std::uint32_t kGelBlue = 0x3a8ef0ffu;
  static constexpr float kMenuRowH = 20.0f;
  static constexpr float kMenuW = 190.0f;
  static constexpr std::uint32_t kInkOff = 0x9a9a9effu;
  static constexpr std::uint32_t kMenuBlueTop = 0x6289ecffu;
  static constexpr std::uint32_t kMenuBlueBottom = 0x2c5fdcffu;
};

}  // namespace glim::classic
