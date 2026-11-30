#pragma once

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "glim/shell/ClipboardEdits.h"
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

enum class TextClipboard : std::uint8_t { Cut, Copy, Paste };

using TextKeyCommand = std::variant<TextInputChange, TextClipboard>;

// The PC key bindings (Windows, GNOME, KDE, Android hardware keyboards) as
// changes or clipboard edits; nullopt when the chord types or is not an
// edit. Up and Down go to a multi-line field's start and end (fields do not
// move by line yet) and stay focus moves in a single-line field, so a
// D-pad sending the same codes is never trapped.
inline std::optional<TextKeyCommand> textKeyCommand(const TextKeyChord& chord, bool multiline) {
  using K = TextKey;
  using O = TextInputOp;
  using U = TextInputUnit;
  if (chord.alt) return std::nullopt;
  const auto change = [](O op, U unit, bool extend) -> std::optional<TextKeyCommand> {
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
      if (chord.shift && !chord.ctrl) return TextClipboard::Cut;
      return change(O::DeleteForward, step, false);
    case K::Insert:
      if (chord.ctrl) return TextClipboard::Copy;
      if (chord.shift) return TextClipboard::Paste;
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
      return TextClipboard::Cut;
    case K::C:
      return TextClipboard::Copy;
    case K::V:
      return TextClipboard::Paste;
    default:
      return std::nullopt;
  }
}

// What a command does to the focused field; the clipboard edits run
// against the system clipboard, so on the main thread.
inline std::vector<TextInputChange> textKeyEdits(
  const TextInputState& state, const TextKeyCommand& command
) {
  if (const auto* change = std::get_if<TextInputChange>(&command)) return {*change};
  switch (std::get<TextClipboard>(command)) {
    case TextClipboard::Cut:
      return cutSelection(state);
    case TextClipboard::Copy:
      copySelection(state);
      return {};
    case TextClipboard::Paste:
      return pasteClipboard();
  }
  return {};
}

}  // namespace glim::shell
