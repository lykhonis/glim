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

// A tilted plane: depth px from far to near edge, about its center.
struct Plane {
  Vec2 center;
  float depth = 0.0f;
};

// Where a mirror lies on a plane, before the plane's tilt: centered at
// centerX, width px wide, from one share of the plane's depth (from its
// far edge) to another, toward the near edge.
struct MirrorSpot {
  float centerX = 0.0f;
  float width = 0.0f;
  float from = 0.0f;
  float to = 0.0f;
};

// How a source box (size, origin at 0,0) lies flipped on its spot: its
// bottom edge at from, its top at to, scaled to the spot's width.
// anchor is a share of the source box; translate moves that anchor to
// the plane's center, so the mirror tilts about the same pivot as the
// plane.
struct Mirror {
  Vec2 anchor;
  Vec2 translate;
  Vec2 scale;
};

Mirror mirrorOnto(
  Vec2 source, const MirrorSpot& spot, const Plane& plane
);

// Where a window (top left at, size) mirrors on the shelf. The screen's
// width maps onto the shelf's, so the mirror stays on the glass. The
// lower the window's bottom edge, from the screen's top down to the
// shelf's back edge, the nearer and larger the mirror: from the back
// at half size to where the icons stand at full size.
MirrorSpot windowMirrorSpot(
  Vec2 at,
  Vec2 size,
  Vec2 screen,
  const DockLayout& layout,
  const Shelf& shelf,
  const ShelfFrame& frame
);

}  // namespace glim::classic
