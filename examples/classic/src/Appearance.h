#pragma once

// How the desktop looks, as the Settings window sets it: shadow size
// and darkness, and how much the menus let through. Pure; views take
// the values it gives.

#include <cstdint>

namespace glim::classic {

// Each 0..1; 0.5 is the stock look.
struct Appearance {
  float shadowSize = 0.5f;
  float shadowDarkness = 0.5f;
  float translucency = 0.5f;
};

struct ShadowLook {
  float sigma = 0.0f;
  float offsetY = 0.0f;
  std::uint32_t color = 0;
};

enum class Elevation : std::uint8_t {
  Menu,
  Panel,
  FrontWindow,
  BackWindow
};

// The menu bar and its menus: frost behind, then a white sheet this
// opaque (the bar a little more see-through than a dropped menu).
struct MenuLook {
  float frost = 16.0f;
  float barAlpha = 0.0f;
  float panelAlpha = 0.0f;
};

MenuLook menuLook(const Appearance& a);

// The shadow something at this elevation casts. Size steps in quarters
// through paint's blur tiers (none at 0); darkness scales the alpha.
ShadowLook shadowFor(Elevation e, const Appearance& a);

}  // namespace glim::classic
