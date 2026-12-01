#pragma once

#include <cstdint>
#include <optional>

#include "glim/shell/TextInput.h"

namespace glim::shell {

// The keys a text field acts on outside the IME. Shells map their platform
// key codes (xkb keysyms, Android key codes) onto these.
enum class TextKey : std::uint8_t {
  Left,
  Right,
  Up,
  Down,
  Home,
  End,
  Backspace,
  Delete,
  Insert,
  A,
  C,
  V,
  X,
  Y,
  Z,
};

struct TextKeyChord {
  TextKey key = TextKey::Left;
  bool shift = false;
  bool ctrl = false;
  bool alt = false;
};

// The PC key bindings (Windows, GNOME, KDE, Android hardware keyboards) as
// changes, clipboard edits included; nullopt when the chord types or is not an
// edit. Up and Down go to a multi-line field's start and end (fields do not
// move by line yet) and stay focus moves in a single-line field, so a
// D-pad sending the same codes is never trapped.
inline std::optional<TextInputChange> textKeyCommand(const TextKeyChord& chord, bool multiline) {
  using K = TextKey;
  using O = TextInputOp;
  using U = TextInputUnit;
  if (chord.alt) return std::nullopt;
  const auto change = [](O op, U unit, bool extend) -> std::optional<TextInputChange> {
    return TextInputChange{.op = op, .unit = unit, .extend = extend};
  };
  const U step = chord.ctrl ? U::Word : U::Character;
  const U line = chord.ctrl ? U::Document : U::Line;
  switch (chord.key) {
    case K::Left:
      return change(O::MoveLeft, step, chord.shift);
    case K::Right:
      return change(O::MoveRight, step, chord.shift);
    case K::Home:
      return change(O::MoveLeft, line, chord.shift);
    case K::End:
      return change(O::MoveRight, line, chord.shift);
    case K::Up:
      if (!multiline) return std::nullopt;
      return change(O::MoveLeft, U::Document, chord.shift);
    case K::Down:
      if (!multiline) return std::nullopt;
      return change(O::MoveRight, U::Document, chord.shift);
    case K::Backspace:
      return change(O::DeleteBackward, step, false);
    case K::Delete:
      if (chord.shift && !chord.ctrl) return change(O::Cut, U::Character, false);
      return change(O::DeleteForward, step, false);
    case K::Insert:
      if (chord.ctrl) return change(O::Copy, U::Character, false);
      if (chord.shift) return change(O::Paste, U::Character, false);
      return std::nullopt;
    default:
      break;
  }
  if (!chord.ctrl) return std::nullopt;
  switch (chord.key) {
    case K::A:
      return change(O::SelectAll, U::Character, false);
    case K::Z:
      return change(chord.shift ? O::Redo : O::Undo, U::Character, false);
    case K::Y:
      return change(O::Redo, U::Character, false);
    case K::X:
      return change(O::Cut, U::Character, false);
    case K::C:
      return change(O::Copy, U::Character, false);
    case K::V:
      return change(O::Paste, U::Character, false);
    default:
      return std::nullopt;
  }
}

}  // namespace glim::shell
