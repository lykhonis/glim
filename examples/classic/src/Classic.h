#pragma once

// The app: its state in the Store, the rules applied to it, and the
// desktop built from the result.

#include <glim/paint/Context.h>
#include <glim/toolkit.h>
#include <glim/toolkit/host/Chrome.h>
#include <glim/toolkit/host/EditMenu.h>
#include <glim/toolkit/host/Paint.h>

#include <string>

#include "Appearance.h"

namespace glim::classic {

inline constexpr Vec2 kScreen{1024.0f, 640.0f};

// chrome is the window's: its buttons show while the pointer is over
// the corner they sit in, and Quit closes it. edits reach the focused
// field from the Edit menu.
toolkit::Block classicTree(
  toolkit::Scope app,
  Vec2 screen,
  const toolkit::host::WindowChrome& chrome = {},
  const toolkit::host::EditCommands& edits = {}
);

// The window's size as of the last painted frame, kScreen before one.
Vec2 screenSize(toolkit::Scope app);
// Per frame, before paint: records the frame's size, so the next build
// lays out for it, and loads the wallpaper into this context once.
void prepareClassic(paint::Context& ctx, toolkit::Store& store);

// The look the Settings window's sliders hold.
Appearance appearanceIn(toolkit::Store& store);

// The app's headless surface: what tests and the GPU golden read.
std::string classicDump(toolkit::Store& store, Vec2 screen = kScreen);
std::string classicA11yDump(
  toolkit::Store& store, Vec2 screen = kScreen
);
void paintClassicScene(
  paint::Context& ctx,
  toolkit::host::LayerFeed& feed,
  toolkit::Store& store
);

}  // namespace glim::classic
