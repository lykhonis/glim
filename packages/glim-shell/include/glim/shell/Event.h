#pragma once

#include <chrono>

namespace glim::shell {

enum class EventType {
  None,
  WindowClosed,
  WindowResized,
  Frame,
  KeyDown,
  KeyUp,
  PointerDown,
  PointerUp,
  // Without a button down (PointerButton::None) a move hovers.
  PointerMove,
  // The pointer left the window.
  PointerLeave,
  Wheel,
  // The OS's accessibility display settings changed; read Window::a11yPrefs.
  A11yPrefsChanged,
};

enum class Key {
  Unknown,
  Enter,
  Escape,
  Back,
  DpadUp,
  DpadDown,
  DpadLeft,
  DpadRight,
  DpadCenter,
};

enum class PointerButton {
  None,
  Left,
  Right,
  Middle,
};

class Event {
 public:
  Event() = default;
  explicit Event(EventType type) : type_(type) {}

  EventType type() const { return type_; }
  int width() const { return width_; }
  int height() const { return height_; }
  float x() const { return x_; }
  float y() const { return y_; }
  Key key() const { return key_; }
  PointerButton button() const { return button_; }
  int pointerId() const { return pointerId_; }
  // Shift held on a pointer press.
  bool shift() const { return shift_; }
  // Wheel in logical px, web sign (dy > 0 reveals below); AppKit deltas negated.
  float dx() const { return dx_; }
  float dy() const { return dy_; }
  // Frame: when the frame it asks for is due on screen, from the display
  // link; the zero time point where the shell cannot tell.
  std::chrono::steady_clock::time_point frameTime() const { return frameTime_; }

  Event& setSize(int w, int h) {
    width_ = w;
    height_ = h;
    return *this;
  }

  Event& setPoint(float x, float y) {
    x_ = x;
    y_ = y;
    return *this;
  }

  Event& setKey(Key key) {
    key_ = key;
    return *this;
  }

  Event& setButton(PointerButton button) {
    button_ = button;
    return *this;
  }

  Event& setPointerId(int id) {
    pointerId_ = id;
    return *this;
  }

  Event& setShift(bool shift) {
    shift_ = shift;
    return *this;
  }

  Event& setScroll(float dx, float dy) {
    dx_ = dx;
    dy_ = dy;
    return *this;
  }

  Event& setFrameTime(std::chrono::steady_clock::time_point at) {
    frameTime_ = at;
    return *this;
  }

  explicit operator bool() const { return type_ != EventType::None; }

 private:
  EventType type_ = EventType::None;
  int width_ = 0;
  int height_ = 0;
  float x_ = 0;
  float y_ = 0;
  Key key_ = Key::Unknown;
  PointerButton button_ = PointerButton::None;
  int pointerId_ = 0;
  bool shift_ = false;
  float dx_ = 0;
  float dy_ = 0;
  std::chrono::steady_clock::time_point frameTime_{};
};

}  // namespace glim::shell
