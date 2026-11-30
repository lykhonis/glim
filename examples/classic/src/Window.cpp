#include "Window.h"

#include <algorithm>

namespace glim::classic {

Vec2 windowHome(const WindowBounds& b) {
  return clampWindow({(b.screen.x - b.size.x) / 2, b.top + 50}, b);
}

Vec2 clampWindow(Vec2 at, const WindowBounds& b) {
  return {
    std::clamp(at.x, b.keep - b.size.x, b.screen.x - b.keep),
    std::clamp(at.y, b.top, std::max(b.top, b.screen.y - b.grip)),
  };
}

Vec2 dragWindow(Vec2 at, Vec2 travel, const WindowBounds& b) {
  return clampWindow({at.x + travel.x, at.y + travel.y}, b);
}

}  // namespace glim::classic
