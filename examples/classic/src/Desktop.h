#pragma once

// The desktop's views: they place and draw values the app computed and
// wire taps back to it. No rules live here.

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Appearance.h"
#include "Desk.h"
#include "Dock.h"
#include "Menus.h"
#include "widgets/Photo.h"
#include "glim/toolkit.h"

namespace glim::classic {

// What a window's title bar does: a drag moves the window by its travel
// from the press, and its release raises it.
struct TitleBarView {
  std::function<void(Vec2 travel)> drag;
  toolkit::Action raise;
};

struct NotesView {
  toolkit::State<toolkit::TextEdit> title;
  toolkit::State<toolkit::TextEdit> body;
  toolkit::State<toolkit::TextEdit> password;
  std::string status;
  toolkit::Action save;
  TitleBarView titleBar;
};

// The appearance's sliders, each 0..1.
struct SettingsView {
  toolkit::State<float> shadowSize;
  toolkit::State<float> shadowDarkness;
  toolkit::State<float> translucency;
  toolkit::Action done;
  TitleBarView titleBar;
};

struct DockIconView {
  DockApp app;
  bool running = false;
  // How far the icon hops above its place, px.
  float lift = 0.0f;
};

// A window the shelf mirrors, and where its image lands.
struct ShelfImage {
  toolkit::Block window;
  Vec2 size;
  ShelfReflection at;
};

struct DockView {
  Vec2 screen;
  DockLayout layout;
  std::vector<DockIconView> icons;
  toolkit::State<std::optional<float>> pointer;
  std::function<void(std::size_t)> launch;
  // Back to front.
  std::vector<ShelfImage> mirrors;
};

struct MenuBarView {
  float width = 0.0f;
  std::vector<Menu> menus;
  MenuState state;
  std::function<void(MenuState)> set;
  std::function<void(MenuCommand)> run;
  // The open menu's shadow, and the frost and sheets of the bar and
  // menus.
  ShadowLook shadow;
  MenuLook look;
};

struct AboutView {
  bool open = false;
  toolkit::Action close;
  ShadowLook shadow;
};

// An open window: which, where, and where its image lands on the shelf.
struct WindowSlot {
  WindowId id = WindowId::Notes;
  Vec2 at;
  std::optional<ShelfReflection> mirror;
  ShadowLook shadow;
};

struct DesktopView {
  Vec2 screen;
  Photo wallpaper;
  NotesView notes;
  SettingsView settings;
  MenuBarView menuBar;
  AboutView about;
  // Back to front.
  std::vector<WindowSlot> windows;
  // Shows or hides the native window's own buttons; empty offscreen.
  std::function<void(bool visible)> windowButtons;
  DockView dock;
};

inline constexpr Vec2 kNotesSize{460.0f, 290.0f};
inline constexpr Vec2 kSettingsSize{300.0f, 250.0f};
// The native window's corner its buttons sit in.
inline constexpr Vec2 kButtonsCorner{80.0f, 28.0f};

// The bar's titles; the open one drops its menu, and a press anywhere
// else closes it.
toolkit::Block menuBar(const MenuBarView& v, Vec2 screen);
toolkit::Block aboutPanel(const AboutView& v, Vec2 screen);
// Hovering the corner shows the window's buttons; it draws nothing and
// takes no press, so the window drags from there too.
toolkit::Block buttonsCorner(std::function<void(bool visible)> show);
toolkit::Block notesWindow(const NotesView& v);
toolkit::Block settingsWindow(const SettingsView& v);
// The line the icons stand on, near the shelf's back.
float dockBaseline(Vec2 screen);
// The glass floor alone, laid down in place.
toolkit::Block dockShelf(const DockView& v);
toolkit::Block dock(const DockView& v);
toolkit::Block desktop(const DesktopView& v);

}  // namespace glim::classic
