#include <glim/shell/Event.h>
#include <glim/shell/Window.h>

#include <optional>
#include <string>

#include "Shown.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten/html5.h>

// Defined in text_input.lib.js.
extern "C" void glim_web_canvas_init(const char* selector);
#endif

namespace glim::shell::detail {

#if defined(__EMSCRIPTEN__)
namespace {

PointerButton button(unsigned short b) {
  switch (b) {
    case 0:
      return PointerButton::Left;
    case 1:
      return PointerButton::Middle;
    case 2:
      return PointerButton::Right;
    default:
      return PointerButton::None;
  }
}

EM_BOOL onMouse(int type, const EmscriptenMouseEvent* m, void* user) {
  auto* window = static_cast<Window*>(user);
  const EventType t = type == EMSCRIPTEN_EVENT_MOUSEDOWN ? EventType::PointerDown
                      : type == EMSCRIPTEN_EVENT_MOUSEUP ? EventType::PointerUp
                                                         : EventType::PointerMove;
  Event e(t);
  e.setPoint(static_cast<float>(m->targetX), static_cast<float>(m->targetY));
  // A move with no button held hovers; button names the last one pressed.
  const bool hover = t == EventType::PointerMove && m->buttons == 0;
  e.setButton(hover ? PointerButton::None : button(m->button));
  e.setShift(m->shiftKey);
  window->dispatch(e);
  // A handled press keeps the page from moving focus off the text bridge.
  return t == EventType::PointerDown;
}

EM_BOOL onLeave(int, const EmscriptenMouseEvent*, void* user) {
  static_cast<Window*>(user)->dispatch(Event(EventType::PointerLeave));
  return false;
}

EM_BOOL onWheel(int, const EmscriptenWheelEvent* w, void* user) {
  Event e(EventType::Wheel);
  e.setPoint(static_cast<float>(w->mouse.targetX), static_cast<float>(w->mouse.targetY));
  e.setScroll(static_cast<float>(w->deltaX), static_cast<float>(w->deltaY));
  static_cast<Window*>(user)->dispatch(e);
  return true;
}

std::optional<TextKey> arrow(const std::string& k) {
  if (k == "ArrowUp") return TextKey::Up;
  if (k == "ArrowDown") return TextKey::Down;
  if (k == "ArrowLeft") return TextKey::Left;
  if (k == "ArrowRight") return TextKey::Right;
  return std::nullopt;
}

Key key(const char* name) {
  const std::string k = name;
  if (k == "Enter") return Key::Enter;
  if (k == "Escape") return Key::Escape;
  // The arrows a focused field takes move its caret in the text bridge.
  const std::optional<TextKey> a = arrow(k);
  if (!a || textInputTakes(*a)) return Key::Unknown;
  switch (*a) {
    case TextKey::Up:
      return Key::DpadUp;
    case TextKey::Down:
      return Key::DpadDown;
    case TextKey::Left:
      return Key::DpadLeft;
    default:
      return Key::DpadRight;
  }
}

EM_BOOL onKey(int type, const EmscriptenKeyboardEvent* k, void* user) {
  const Key mapped = key(k->key);
  if (mapped == Key::Unknown) return false;
  Event e(type == EMSCRIPTEN_EVENT_KEYDOWN ? EventType::KeyDown : EventType::KeyUp);
  e.setKey(mapped);
  static_cast<Window*>(user)->dispatch(e);
  return true;
}

}  // namespace

void listen(Window* window, const std::string& selector) {
  const char* target = selector.c_str();
  glim_web_canvas_init(target);
  emscripten_set_mousedown_callback(target, window, true, onMouse);
  emscripten_set_mouseup_callback(target, window, true, onMouse);
  emscripten_set_mousemove_callback(target, window, true, onMouse);
  emscripten_set_mouseleave_callback(target, window, true, onLeave);
  emscripten_set_wheel_callback(target, window, true, onWheel);
  emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, window, true, onKey);
  emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, window, true, onKey);
}
#else
void listen(Window*, const std::string&) {}
#endif

}  // namespace glim::shell::detail
