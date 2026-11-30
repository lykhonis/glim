#pragma once

// The desktop's views: they place and draw values the app computed and
// wire taps back to it. No rules live here.

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Dock.h"
#include "widgets/Photo.h"
#include "glim/toolkit.h"

namespace glim::classic {

struct NotesView {
  toolkit::State<toolkit::TextEdit> title;
  toolkit::State<toolkit::TextEdit> body;
  toolkit::State<toolkit::TextEdit> password;
  std::string status;
  toolkit::Action save;
  // The title bar's grab point, and what a drag from it does.
  toolkit::State<Vec2> grab;
  std::function<void(Vec2 travel)> drag;
};

struct DockIconView {
  DockApp app;
  bool running = false;
};

struct DockView {
  Vec2 screen;
  DockLayout layout;
  std::vector<DockIconView> icons;
  toolkit::State<std::optional<float>> pointer;
  std::function<void(std::size_t)> launch;
  // What the shelf mirrors, and where it stands.
  toolkit::Block window;
  Vec2 windowSize;
  float windowCenterX = 0.0f;
};

struct DesktopView {
  Vec2 screen;
  Photo wallpaper;
  NotesView notes;
  Vec2 windowAt;
  // Shows or hides the native window's own buttons; empty offscreen.
  std::function<void(bool visible)> windowButtons;
  DockView dock;
};

inline constexpr Vec2 kNotesSize{460.0f, 290.0f};
// The native window's corner its buttons sit in.
inline constexpr Vec2 kButtonsCorner{80.0f, 28.0f};

toolkit::Block menuBar(float width);
// Hovering the corner shows the window's buttons; it draws nothing and
// takes no press, so the window drags from there too.
toolkit::Block buttonsCorner(std::function<void(bool visible)> show);
toolkit::Block notesWindow(const NotesView& v);
// The line the icons stand on, near the shelf's back.
float dockBaseline(Vec2 screen);
// The glass floor alone, laid down in place.
toolkit::Block dockShelf(const DockView& v);
toolkit::Block dock(const DockView& v);
toolkit::Block desktop(const DesktopView& v);

}  // namespace glim::classic
