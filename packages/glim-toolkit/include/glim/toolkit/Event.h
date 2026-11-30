#pragma once

#include <functional>
#include <optional>
#include <typeinfo>

namespace glim {
namespace toolkit {

struct Engine;

enum class Key { Left, Right, Up, Down, Next, Prev, Activate };

// Pointer events carry Screen's run time (seconds) so a handler can
// measure speed without a clock of its own; 0 when built by hand. engine is
// the one the event was dispatched under (text measurement, theme), null
// when built by hand.
struct PointerDown {
  float x = 0;
  float y = 0;
  float time = 0;
  // Shift held: the press extends a selection instead of starting one.
  bool shift = false;
  const Engine* engine = nullptr;
};
struct PointerUp {
  float x = 0;
  float y = 0;
  float time = 0;
};
struct PointerMove {
  float x = 0;
  float y = 0;
  // Set on drags. Screen sends unpressed moves to hover tags, never to
  // handlers; one built clear by hand is a hover and is ignored.
  bool pressed = false;
  float time = 0;
  const Engine* engine = nullptr;
};
struct Wheel {
  float x = 0;
  float y = 0;
  // Logical-pixel deltas; positive dy reveals content below.
  float dx = 0;
  float dy = 0;
};
struct KeyPress {
  Key key = Key::Activate;
};
struct Activate {};
// A screen reader's increment (+1) or decrement (-1), delivered to the node
// under its a11y frame like a tap.
struct Adjust {
  int step = 1;
};
struct TextChange;
// A shell's text input change, routed to the focused field.
struct TextInput {
  const TextChange* change = nullptr;
};
struct TextFocus;
// Asks the focused node whether it edits text; a field fills out.
struct TextProbe {
  TextFocus* out = nullptr;
};

class Event {
 public:
  template <class E>
  static Event borrow(const E& e) {
    return Event(static_cast<const void*>(&e), &typeid(E));
  }
  template <class E>
  std::optional<std::reference_wrapper<const E>> as() const {
    if (*type_ == typeid(E)) return std::cref(*static_cast<const E*>(ptr_));
    return std::nullopt;
  }
  template <class E>
  bool is() const {
    return *type_ == typeid(E);
  }

 private:
  Event(const void* ptr, const std::type_info* type) : ptr_(ptr), type_(type) {}
  const void* ptr_;
  const std::type_info* type_;
};

}  // namespace toolkit
}  // namespace glim
