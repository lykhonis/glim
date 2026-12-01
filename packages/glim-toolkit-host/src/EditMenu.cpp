#include "glim/toolkit/host/EditMenu.h"

#include <glim/toolkit.h>

#include <string>
#include <utility>

namespace glim::toolkit::host {

namespace {

std::vector<TextAction> focusActions(
  const TextFocus& focus, const ClipboardAccess& clipboard, bool history
) {
  const bool canPaste =
    clipboard.read(shell::ClipboardSource::Clipboard).status == shell::ClipboardStatus::Ok;
  return textActions(focus.edit, focus.rules, canPaste, history);
}

}  // namespace

std::vector<TextAction> editMenuActions(
  const Screen& screen,
  const Block& tree,
  const Box& box,
  const Engine& engine,
  const ClipboardAccess& clipboard
) {
  const std::optional<TextFocus> focus = screen.textFocus(tree, box, engine);
  if (!focus) return {};
  return focusActions(*focus, clipboard, false);
}

bool runEditAction(
  Screen& screen,
  const Block& tree,
  const Box& box,
  TextAction action,
  const Engine& engine,
  const ClipboardAccess& clipboard,
  shell::ClipboardSource source
) {
  const std::optional<TextFocus> focus = screen.textFocus(tree, box, engine);
  if (!focus) return false;
  std::string pasted;
  if (action == TextAction::Paste) {
    shell::ClipboardText read = clipboard.read(source);
    if (read.status != shell::ClipboardStatus::Ok) return false;
    pasted = std::move(read.text);
  }
  const TextActionStep step = textActionStep(action, focus->edit, focus->rules, pasted);
  if (step.copy && clipboard.write(*step.copy) != shell::ClipboardStatus::Ok) return false;
  return step.change && screen.text(tree, box, *step.change, engine);
}

Block withEditMenu(
  Block tree,
  const Screen& screen,
  const std::vector<TextAction>& actions,
  std::function<void(TextAction)> pick
) {
  if (!screen.menuAt) return tree;
  return stack(
    std::move(tree), editMenu(screen.menuAt->x, screen.menuAt->y, actions, std::move(pick))
  );
}

EditCommands editCommands(const Engine& engine) {
  const auto commands = engine.get<EditCommands>();
  return commands ? commands->get() : EditCommands{};
}

void EditRouter::noteFocus(
  const Screen& screen, const Block& tree, const Box& box, const Engine& engine
) {
  std::optional<TextFocus> focus = screen.textFocus(tree, box, engine);
  if (focus) {
    field_ = screen.focus;
  } else if (field_ >= 0) {
    focus = textFocusAt(tree, box, field_, engine);
  }
  focus_ = std::move(focus);
}

void EditRouter::pick(TextAction action, int field) { pending_ = {action, field}; }

EditCommands EditRouter::commands() {
  return {
    [this] {
      if (!focus_) return std::vector<TextAction>{};
      return focusActions(*focus_, clipboard_, true);
    },
    [this](TextAction action) { pick(action, field_); },
  };
}

bool EditRouter::runPending(
  Screen& screen, const std::function<std::pair<Block, Box>()>& build, const Engine& engine
) {
  if (!pending_) return false;
  const auto [action, field] = *pending_;
  pending_.reset();
  screen.focus = field;
  screen.drag = -1;
  auto [tree, box] = build();
  return runEditAction(screen, tree, box, action, engine, clipboard_);
}

}  // namespace glim::toolkit::host
