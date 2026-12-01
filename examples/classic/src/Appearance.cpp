#include "Appearance.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace glim::classic {

namespace {

struct Stock {
  float sigma;
  float offsetY;
  float alpha;
  // Where sigma sits on the tier ladder below.
  int tier;
};

// paint's shadow blur tiers past none (Merge.cpp snaps sigma to them).
constexpr std::array<float, 4> kTiers{4.0f, 8.0f, 16.0f, 24.0f};

Stock stockOf(Elevation e) {
  switch (e) {
    case Elevation::Menu:
      return {8.0f, 4.0f, 0x60, 1};
    case Elevation::Panel:
      return {14.0f, 8.0f, 0x70, 2};
    case Elevation::FrontWindow:
      return {18.0f, 12.0f, 0x80, 2};
    case Elevation::BackWindow:
      return {8.0f, 6.0f, 0x50, 1};
  }
  return {0.0f, 0.0f, 0.0f, 0};
}

}  // namespace

MenuLook menuLook(const Appearance& a) {
  const float t = std::clamp(a.translucency, 0.0f, 1.0f);
  const float bar = 0.95f - 0.6f * t;
  return {
    .frost = 16.0f,
    .barAlpha = bar,
    .panelAlpha = std::min(1.0f, bar + 0.2f),
  };
}

ShadowLook shadowFor(Elevation e, const Appearance& a) {
  const Stock s = stockOf(e);
  const int step = static_cast<int>(
    std::lround(std::clamp(a.shadowSize, 0.0f, 1.0f) * 4.0f)
  );
  float sigma = s.sigma;
  if (step == 0) {
    sigma = 0.0f;
  } else if (step != 2) {
    const int tier = std::clamp(
      s.tier + step - 2, 0, static_cast<int>(kTiers.size()) - 1
    );
    sigma = kTiers[static_cast<std::size_t>(tier)];
  }
  const float alpha = std::clamp(
    std::round(
      s.alpha * 2.0f * std::clamp(a.shadowDarkness, 0.0f, 1.0f)
    ),
    0.0f,
    255.0f
  );
  return {
    .sigma = sigma,
    .offsetY = s.offsetY * sigma / s.sigma,
    .color = static_cast<std::uint32_t>(alpha),
  };
}

}  // namespace glim::classic
