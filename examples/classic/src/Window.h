#pragma once

// Where a window sits on the desktop: its home, and how a drag moves
// it while its title bar stays within reach.

#include <glim/math.h>

namespace glim::classic {

struct WindowBounds {
  Vec2 screen;
  Vec2 size;
  // The menu bar's height: the title bar never goes above it.
  float top = 0.0f;
  // The title bar's height: it never goes below the screen.
  float grip = 0.0f;
  // How much of the window stays on screen sideways, px.
  float keep = 80.0f;
};

// Centered across, a little below the menu bar.
Vec2 windowHome(const WindowBounds& b);
Vec2 clampWindow(Vec2 at, const WindowBounds& b);
// at moved by the pointer's travel since the press, then clamped.
Vec2 dragWindow(Vec2 at, Vec2 travel, const WindowBounds& b);

}  // namespace glim::classic
