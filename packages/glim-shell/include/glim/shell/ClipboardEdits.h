#pragma once

#include <glim/shell/Clipboard.h>
#include <glim/shell/TextInput.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace glim::shell {

// The platform's copy, cut and paste on the focused field, against the
// system clipboard. Main thread only, as the clipboard is.

// What copy takes: the selection, never a secure field's.
inline std::optional<std::string> selectionToCopy(const TextInputState& state) {
  if (!state.active || state.secure || state.selection.length == 0) return std::nullopt;
  return state.text.substr(state.selection.start, state.selection.length);
}

// Paste inserts the clipboard's text only when it has some.
inline std::vector<TextInputChange> pasteText(ClipboardText pasted) {
  if (pasted.status != ClipboardStatus::Ok) return {};
  return {{.op = TextInputOp::Insert, .text = std::move(pasted.text)}};
}

using ClipboardWrite = ClipboardStatus (*)(std::string_view);

inline void copySelection(const TextInputState& state, ClipboardWrite write = writeClipboard) {
  if (auto text = selectionToCopy(state)) write(*text);
}

// Cut deletes only what the clipboard took, so a refused write loses nothing.
inline std::vector<TextInputChange> cutSelection(
  const TextInputState& state, ClipboardWrite write = writeClipboard
) {
  const std::optional<std::string> text = selectionToCopy(state);
  if (!text || write(*text) != ClipboardStatus::Ok) return {};
  return {{.op = TextInputOp::DeleteBackward}};
}

inline std::vector<TextInputChange> pasteClipboard() { return pasteText(readClipboard()); }

}  // namespace glim::shell
