#pragma once

// The Dock's rules as plain values: which apps it holds, how big each
// icon grows near the pointer, and where every icon and the shelf sit.
// Views draw these boxes; the pointer pad reads them back to launch.

#include <glim/math.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace glim::classic {

enum class DockArt : std::uint8_t {
  Files,
  Web,
  Mail,
  Notes,
  Photos,
  Music,
  Clock,
  Settings,
  Trash,
};

struct DockApp {
  std::string name;
  DockArt art = DockArt::Files;
  bool runningAtStart = false;
};

const std::vector<DockApp>& dockApps();

struct DockMetrics {
  float base = 52.0f;
  float peak = 84.0f;
  float gap = 10.0f;
  // How far from the pointer an icon still grows.
  float reach = 150.0f;
  // Shelf beyond the first and last icon.
  float pad = 22.0f;
};

// An icon's size at distance px from the pointer: peak on it, easing
// down to base at reach and beyond.
float magnified(float distance, const DockMetrics& m);

// x is the icon's left edge; every icon stands on the same baseline.
struct DockSlot {
  float x = 0.0f;
  float size = 0.0f;
};

struct DockLayout {
  std::vector<DockSlot> slots;
  float left = 0.0f;
  float width = 0.0f;
};

// Icons centered on centerX at rest. With a pointer, icons grow by
// their rest distance to it, and the point under the pointer stays
// under it, so the icon it is over never slides away.
DockLayout dockLayout(
  std::size_t count,
  float centerX,
  std::optional<float> pointerX,
  const DockMetrics& m
);

// The icon whose column (icon plus half a gap each side) holds x.
std::optional<std::size_t> slotAt(const DockLayout& layout, float x);

// The glass shelf as drawn: depth px from far to near edge, laid down
// by tilt degrees about its middle line and seen from perspective px,
// so its near edge is the widest. Icons stand stand of its depth
// behind the middle.
struct Shelf {
  float depth = 96.0f;
  float tilt = 64.0f;
  float perspective = 420.0f;
  float stand = 0.25f;
};

// Where a point localY px from the middle line (negative toward the far
// edge) lands on screen, relative to the middle line.
float shelfY(const Shelf& s, float localY);

// The shelf on a screen of the given height, in screen y: its back
// edge, its middle line, the line the icons stand on, and its front
// edge, which is the screen's bottom.
struct ShelfFrame {
  float back = 0.0f;
  float middle = 0.0f;
  float baseline = 0.0f;
  float front = 0.0f;
};

ShelfFrame shelfFrame(const Shelf& s, float screenHeight);

// A window's image in the shelf, a mirror whose far edge is the screen
// line frame.back: a window point h px above that line lands h px into
// the shelf's depth, at the same x along the shelf. In the shelf's flat
// plane (origin at its far left corner, y toward the near edge): where
// the window's bottom-left corner lands, and how much of the shelf's
// depth the image covers.
struct ShelfReflection {
  Vec2 at;
  float depth = 0.0f;
};

// Nullopt when none of the image lands on the shelf: the window stands
// higher above it than the shelf is deep, or wholly below its back
// edge.
std::optional<ShelfReflection> shelfReflection(
  const Rect& window,
  const DockLayout& layout,
  const Shelf& shelf,
  const ShelfFrame& frame
);

}  // namespace glim::classic
