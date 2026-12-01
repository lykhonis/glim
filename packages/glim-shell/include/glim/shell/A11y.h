#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <glim/math.h>
#include <glim/shell/TextInput.h>

namespace glim::shell {

// The OS's accessibility display settings. A shell with none reports
// these defaults and never sends A11yPrefsChanged.
struct A11yPrefs {
  bool reduceMotion = false;
  bool highContrast = false;
  bool reduceTransparency = false;
};

enum class A11yRole { Group, Text, Heading, Button, Switch, Slider, TextField, Image };

// One element of the OS accessibility tree; frames are window-logical.
struct A11yElement {
  A11yRole role = A11yRole::Group;
  std::string label;
  std::string value;
  Rect frame{};
  // Index of the enclosing element in the same list; -1 at the top.
  int parent = -1;
  bool checked = false;
  bool disabled = false;
  // Takes increment / decrement (a slider, a stepper).
  bool adjustable = false;
  // Holds the app's keyboard focus; the OS cursor follows it.
  bool focused = false;
  // The value is a mask; the OS must treat the element as secure text.
  bool secure = false;
  // Selected text as a byte range into value; a caret when empty.
  std::optional<TextInputRange> selection;
};

inline bool operator==(const A11yElement& a, const A11yElement& b) {
  return a.role == b.role && a.label == b.label && a.value == b.value &&
         a.frame.origin.x == b.frame.origin.x && a.frame.origin.y == b.frame.origin.y &&
         a.frame.size.x == b.frame.size.x && a.frame.size.y == b.frame.size.y &&
         a.parent == b.parent && a.checked == b.checked && a.disabled == b.disabled &&
         a.adjustable == b.adjustable && a.focused == b.focused && a.secure == b.secure &&
         a.selection.has_value() == b.selection.has_value() &&
         (!a.selection ||
          (a.selection->start == b.selection->start && a.selection->length == b.selection->length));
}

// Index of the focused element; -1 when none is.
inline int focusedIndex(const std::vector<A11yElement>& elements) {
  for (std::size_t i = 0; i < elements.size(); ++i) {
    if (elements[i].focused) return static_cast<int>(i);
  }
  return -1;
}

// Focus: the OS cursor (VoiceOver) moved onto the element.
enum class A11yCommand { Activate, Increment, Decrement, Focus };

// A screen reader acted on the element at this index of the last list.
using A11yPerform = std::function<void(int index, A11yCommand)>;

}  // namespace glim::shell
