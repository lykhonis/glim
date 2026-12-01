#pragma once

// The desk: which windows are open, where they sit, and which is in
// front. Pure rules on plain values; views draw what they say.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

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
// at moved by the pointer's travel, then clamped.
Vec2 dragWindow(Vec2 at, Vec2 travel, const WindowBounds& b);

enum class WindowId : std::uint8_t { Notes, Settings };

struct DeskWindow {
  WindowId id = WindowId::Notes;
  Vec2 size;
  // Where it was put; none keeps it at its home as the screen changes.
  std::optional<Vec2> placed;
  bool open = true;
};
bool operator==(const DeskWindow& a, const DeskWindow& b);

// The screen the windows sit on: its size, and the menu bar and title
// bar heights that bound them.
struct DeskFrame {
  Vec2 screen;
  float top = 0.0f;
  float grip = 0.0f;
};

struct Desk {
  // Back to front.
  std::vector<DeskWindow> windows;
  bool operator==(const Desk&) const = default;
};

// The window a Dock app brings forward, if it has one.
std::optional<WindowId> windowOfApp(const std::string& app);

// The desk at start: Notes open.
Desk startDesk(Vec2 notesSize);
WindowBounds boundsOf(const DeskWindow& w, const DeskFrame& f);
// Where the window is: where it was put, or its home (Notes centered,
// Settings to its right and lower), kept in reach.
Vec2 windowAt(const DeskWindow& w, const DeskFrame& f);
const DeskWindow* findWindow(const Desk& d, WindowId id);
// Opens it in front (adding it with `size` if the desk has none yet).
Desk openWindow(Desk d, WindowId id, Vec2 size);
Desk closeWindow(Desk d, WindowId id);
// Brings it to the front; the others keep their order.
Desk raiseWindow(Desk d, WindowId id);
Desk moveWindow(Desk d, WindowId id, Vec2 travel, const DeskFrame& f);
// The open window in front, if any.
std::optional<WindowId> frontWindow(const Desk& d);

}  // namespace glim::classic
