#include "Dock.h"

#include <algorithm>
#include <cmath>

namespace glim::classic {

const std::vector<DockApp>& dockApps() {
  static const std::vector<DockApp> apps{
    {"Files", DockArt::Files, true},
    {"Web", DockArt::Web, false},
    {"Mail", DockArt::Mail, false},
    {"Notes", DockArt::Notes, true},
    {"Photos", DockArt::Photos, false},
    {"Music", DockArt::Music, false},
    {"Clock", DockArt::Clock, false},
    {"Settings", DockArt::Settings, false},
    {"Trash", DockArt::Trash, false},
  };
  return apps;
}

float magnified(float distance, const DockMetrics& m) {
  const float u = std::abs(distance) / m.reach;
  if (u >= 1.0f) return m.base;
  constexpr float kPi = 3.14159265f;
  const float bell = (std::cos(u * kPi) + 1.0f) / 2.0f;
  return m.base + (m.peak - m.base) * bell;
}

DockLayout dockLayout(
  std::size_t count,
  float centerX,
  std::optional<float> pointerX,
  const DockMetrics& m
) {
  DockLayout out;
  if (count == 0) return out;
  const float pitch = m.base + m.gap;
  const float restWidth = static_cast<float>(count) * pitch - m.gap;
  const float restLeft = centerX - restWidth / 2;
  out.slots.resize(count);
  for (std::size_t i = 0; i < count; ++i) {
    const float restX = restLeft + static_cast<float>(i) * pitch;
    out.slots[i] = {
      restX,
      pointerX ? magnified(*pointerX - (restX + m.base / 2), m)
               : m.base,
    };
  }
  if (pointerX) {
    // The pointer's place along the rest dock, in pitches, holds
    // still: the icon it is over keeps the same share under it.
    const float n = static_cast<float>(count);
    const float u = std::clamp((*pointerX - restLeft) / pitch, 0.0f, n);
    const std::size_t k =
      std::min(static_cast<std::size_t>(std::floor(u)), count - 1);
    const float held = restLeft + u * pitch;
    const auto grown = [&](std::size_t i) {
      return out.slots[i].size + m.gap;
    };
    out.slots[k].x = held - (u - static_cast<float>(k)) * grown(k);
    for (std::size_t i = k + 1; i < count; ++i)
      out.slots[i].x = out.slots[i - 1].x + grown(i - 1);
    for (std::size_t i = k; i-- > 0;)
      out.slots[i].x = out.slots[i + 1].x - grown(i);
  }
  const DockSlot& last = out.slots.back();
  out.left = out.slots.front().x - m.pad;
  out.width = last.x + last.size + m.pad - out.left;
  return out;
}

std::optional<std::size_t> slotAt(const DockLayout& layout, float x) {
  for (std::size_t i = 0; i < layout.slots.size(); ++i) {
    const DockSlot& s = layout.slots[i];
    const float lo =
      i == 0
        ? s.x
        : (layout.slots[i - 1].x + layout.slots[i - 1].size + s.x) / 2;
    const float hi = i + 1 == layout.slots.size()
                       ? s.x + s.size
                       : (s.x + s.size + layout.slots[i + 1].x) / 2;
    if (x >= lo && x < hi) return i;
  }
  return std::nullopt;
}

float shelfY(const Shelf& s, float localY) {
  // As Mat4::rotateX then Mat4::perspective: y turns toward the viewer
  // by sin(tilt) and divides by 1 - z / perspective.
  constexpr float kRad = 3.14159265f / 180.0f;
  const float c = std::cos(s.tilt * kRad), z = std::sin(s.tilt * kRad);
  return c * localY / (1 - z * localY / s.perspective);
}

ShelfFrame shelfFrame(const Shelf& s, float screenHeight) {
  const float middle = screenHeight - shelfY(s, s.depth / 2);
  return {
    middle + shelfY(s, -s.depth / 2),
    middle,
    middle + shelfY(s, -s.depth * s.stand),
    screenHeight,
  };
}

Mirror mirrorOnto(
  Vec2 source, const MirrorSpot& spot, const Plane& plane
) {
  const Vec2 scale{
    spot.width / source.x,
    (spot.to - spot.from) * plane.depth / source.y,
  };
  // Pivot in the source box: the point that lands on the plane's
  // center, with the box's left edge at the spot's left and its top
  // edge, once flipped, at to.
  const float farEdge = plane.center.y - plane.depth / 2;
  const Vec2 pivot{
    (plane.center.x - spot.centerX + spot.width / 2) / scale.x,
    (farEdge + spot.to * plane.depth - plane.center.y) / scale.y,
  };
  return {
    {pivot.x / source.x, pivot.y / source.y},
    {plane.center.x - pivot.x, plane.center.y - pivot.y},
    scale,
  };
}

MirrorSpot windowMirrorSpot(
  Vec2 at,
  Vec2 size,
  Vec2 screen,
  const DockLayout& layout,
  const Shelf& shelf,
  const ShelfFrame& frame
) {
  constexpr float kBack = 0.04f, kSmallest = 0.5f, kReach = 0.45f;
  const float nearness =
    std::clamp((at.y + size.y) / frame.back, 0.0f, 1.0f);
  const float scale = kSmallest + (1 - kSmallest) * nearness;
  const float across = layout.width / screen.x;
  const float width = std::min(size.x * across * scale, layout.width);
  const float from = kBack + (0.5f - shelf.stand - kBack) * nearness;
  return {
    std::clamp(
      layout.left + (at.x + size.x / 2) * across,
      layout.left + width / 2,
      layout.left + layout.width - width / 2
    ),
    width,
    from,
    from + kReach * scale,
  };
}

}  // namespace glim::classic
