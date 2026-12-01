#include "Desk.h"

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

bool operator==(const DeskWindow& a, const DeskWindow& b) {
  const auto same = [](Vec2 p, Vec2 q) {
    return p.x == q.x && p.y == q.y;
  };
  const bool placedSame =
    a.placed.has_value() == b.placed.has_value() &&
    (!a.placed || same(*a.placed, *b.placed));
  return a.id == b.id && same(a.size, b.size) && placedSame &&
         a.open == b.open;
}

Desk startDesk(Vec2 notesSize) {
  return {.windows = {{.id = WindowId::Notes, .size = notesSize}}};
}

WindowBounds boundsOf(const DeskWindow& w, const DeskFrame& f) {
  return {
    .screen = f.screen,
    .size = w.size,
    .top = f.top,
    .grip = f.grip,
  };
}

Vec2 windowAt(const DeskWindow& w, const DeskFrame& f) {
  const WindowBounds b = boundsOf(w, f);
  const Vec2 home =
    w.id == WindowId::Settings
      ? clampWindow({b.screen.x / 2 + 60, b.top + 120}, b)
      : windowHome(b);
  return clampWindow(w.placed.value_or(home), b);
}

std::optional<WindowId> windowOfApp(const std::string& app) {
  if (app == "Notes") return WindowId::Notes;
  if (app == "Settings") return WindowId::Settings;
  return std::nullopt;
}

const DeskWindow* findWindow(const Desk& d, WindowId id) {
  const auto it = std::find_if(
    d.windows.begin(),
    d.windows.end(),
    [id](const DeskWindow& w) { return w.id == id; }
  );
  return it == d.windows.end() ? nullptr : &*it;
}

Desk openWindow(Desk d, WindowId id, Vec2 size) {
  if (!findWindow(d, id))
    d.windows.push_back({.id = id, .size = size, .open = false});
  for (DeskWindow& w : d.windows)
    if (w.id == id) w.open = true;
  return raiseWindow(std::move(d), id);
}

Desk closeWindow(Desk d, WindowId id) {
  for (DeskWindow& w : d.windows)
    if (w.id == id) w.open = false;
  return d;
}

Desk raiseWindow(Desk d, WindowId id) {
  std::stable_partition(
    d.windows.begin(),
    d.windows.end(),
    [id](const DeskWindow& w) { return w.id != id; }
  );
  return d;
}

Desk moveWindow(Desk d, WindowId id, Vec2 travel, const DeskFrame& f) {
  for (DeskWindow& w : d.windows)
    if (w.id == id)
      w.placed = dragWindow(windowAt(w, f), travel, boundsOf(w, f));
  return d;
}

std::optional<WindowId> frontWindow(const Desk& d) {
  for (auto it = d.windows.rbegin(); it != d.windows.rend(); ++it)
    if (it->open) return it->id;
  return std::nullopt;
}

}  // namespace glim::classic
