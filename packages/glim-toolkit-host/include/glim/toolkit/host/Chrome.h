#pragma once

#include <glim/shell/Window.h>

#include <functional>

#include "glim/toolkit/Place.h"

namespace glim {
namespace toolkit {
namespace host {

// Engine service: run() provides one backed by its window. Empty without
// a window (tests, offscreen); apps take it as a dependency.
struct WindowChrome {
  // The window's own buttons (macOS traffic lights) shown or hidden.
  std::function<void(bool visible)> buttonsVisible;
  // Closes the window the platform's way (shell::Window::close), which
  // ends the run.
  std::function<void()> close;
};

inline WindowChrome windowChrome(shell::Window& window) {
  return {
    [&window](bool visible) { window.setWindowButtonsVisible(visible); },
    [&window] { window.close(); },
  };
}

// The run's WindowChrome, or an empty one outside run().
inline WindowChrome windowChrome(const Engine& e) {
  const auto chrome = e.get<WindowChrome>();
  return chrome ? chrome->get() : WindowChrome{};
}

}  // namespace host
}  // namespace toolkit
}  // namespace glim
