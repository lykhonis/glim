#pragma once

#include <glim/shell/TextInput.h>
#include <glim/toolkit/Block.h>
#include <glim/toolkit/Focus.h>
#include <glim/toolkit/Screen.h>
#include <glim/toolkit/TextEdit.h>
#include <glim/toolkit/host/EditMenu.h>

#include <optional>
#include <variant>

namespace glim::toolkit::host {

// The focused field for the shell's text input client; inactive without one.
shell::TextInputState shellTextInput(const std::optional<TextFocus>& focus);
// A shell change as the toolkit takes it: a change to the field, or a
// clipboard action, whose rules the toolkit's action step owns.
using TextInputEdit = std::variant<TextChange, TextAction>;
TextInputEdit toolkitText(const shell::TextInputChange& change);
// Applies a shell change to the focused field; true when the field changed.
bool applyTextInput(
  Screen& screen,
  const Block& tree,
  const Box& box,
  const shell::TextInputChange& change,
  const Engine& engine,
  const ClipboardAccess& clipboard = {}
);

}  // namespace glim::toolkit::host
