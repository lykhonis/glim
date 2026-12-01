#pragma once

#include <glim/math.h>
#include <glim/shell/Clipboard.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace glim::shell {

// Byte offsets into UTF-8 text; each shell converts to its platform's units.
struct TextInputRange {
  std::size_t start = 0;
  std::size_t length = 0;
};

enum class TextInputOp : std::uint8_t {
  Insert,
  Mark,
  Unmark,
  DeleteBackward,
  MoveLeft,
  MoveRight,
  SelectAll,
  DeleteForward,
  SelectWord,
  Undo,
  Redo,
  // The platform set the selection (UIKit, Android, the browser).
  Select,
  // The platform's clipboard edits. The toolkit decides what each takes
  // and gives; the shell only asks.
  Cut,
  Copy,
  Paste,
};

// How far a move or delete reaches.
enum class TextInputUnit : std::uint8_t { Character, Word, Line, Document };

// What the platform's text input client asks of the focused field. Mark
// carries its selection relative to the marked text; extend grows the
// selection instead of moving the caret; source is where Paste reads.
struct TextInputChange {
  TextInputOp op = TextInputOp::Insert;
  std::string text;
  TextInputRange selection;
  TextInputUnit unit = TextInputUnit::Character;
  bool extend = false;
  ClipboardSource source = ClipboardSource::Clipboard;
};

// Where a boundary in the text paints: a byte offset and its window x.
struct TextInputStop {
  std::size_t at = 0;
  float x = 0;
};

// The focused field as the platform's text input client sees it. Inactive
// when focus edits no text; caret is window-logical, the candidate anchor.
// A secure field shows only its mask. Only a multi-line field takes Up and
// Down; a single-line one leaves them to focus.
struct TextInputState {
  bool active = false;
  bool secure = false;
  bool multiline = false;
  std::string text;
  TextInputRange selection;
  std::optional<TextInputRange> marked;
  Rect caret{};
  // The field's frame, window-logical: where the platform's own text
  // gestures (selection handles, the loupe) may act.
  Rect field{};
  // Every cluster boundary, first to last, on the caret's line; platforms
  // place selection handles and map points to positions with them.
  std::vector<TextInputStop> stops;
  // What copy would take, as the toolkit decides: none for a secure field
  // or an empty selection.
  std::optional<std::string> copyable;
};

inline bool stopsEqual(const std::vector<TextInputStop>& a, const std::vector<TextInputStop>& b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (a[i].at != b[i].at || a[i].x != b[i].x) return false;
  }
  return true;
}

// Whether a shell needs to tell its platform anything new.
inline bool sameTextInput(const TextInputState& a, const TextInputState& b) {
  const auto range = [](const TextInputRange& x, const TextInputRange& y) {
    return x.start == y.start && x.length == y.length;
  };
  const bool marked =
    a.marked.has_value() == b.marked.has_value() && (!a.marked || range(*a.marked, *b.marked));
  const auto rect = [](const Rect& x, const Rect& y) {
    return x.origin.x == y.origin.x && x.origin.y == y.origin.y && x.size.x == y.size.x &&
           x.size.y == y.size.y;
  };
  return a.active == b.active && a.secure == b.secure && a.multiline == b.multiline &&
         a.text == b.text && range(a.selection, b.selection) && marked && rect(a.caret, b.caret) &&
         rect(a.field, b.field) && stopsEqual(a.stops, b.stops) && a.copyable == b.copyable;
}

using TextInputCallback = std::function<void(const TextInputChange&)>;

}  // namespace glim::shell
