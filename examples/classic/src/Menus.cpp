#include "Menus.h"

#include <algorithm>

namespace glim::classic {

using toolkit::TextAction;

std::optional<TextAction> editAction(MenuCommand command) {
  switch (command) {
    case MenuCommand::Undo:
      return TextAction::Undo;
    case MenuCommand::Redo:
      return TextAction::Redo;
    case MenuCommand::Cut:
      return TextAction::Cut;
    case MenuCommand::Copy:
      return TextAction::Copy;
    case MenuCommand::Paste:
      return TextAction::Paste;
    case MenuCommand::SelectAll:
      return TextAction::SelectAll;
    default:
      return std::nullopt;
  }
}

std::vector<Menu> menuBarMenus(const MenuAbilities& can) {
  const auto edit = [&](const char* label, MenuCommand command) {
    const std::optional<TextAction> a = editAction(command);
    const bool on =
      a && std::find(can.edits.begin(), can.edits.end(), *a) !=
             can.edits.end();
    return MenuItem{label, command, on};
  };
  return {
    {"Notes",
     {
       {"About Classic", MenuCommand::About, true},
       {"Quit Classic", MenuCommand::Quit, can.quit},
     }},
    {"File",
     {
       {"New Note", MenuCommand::NewNote, true},
       {"Save", MenuCommand::Save, true},
     }},
    {"Edit",
     {
       edit("Undo", MenuCommand::Undo),
       edit("Redo", MenuCommand::Redo),
       edit("Cut", MenuCommand::Cut),
       edit("Copy", MenuCommand::Copy),
       edit("Paste", MenuCommand::Paste),
       edit("Select All", MenuCommand::SelectAll),
     }},
    {"Format", {{"Show Fonts", MenuCommand::ShowFonts, false}}},
    {"Window",
     {
       {"Minimize", MenuCommand::Minimize, false},
       {"Zoom", MenuCommand::Zoom, false},
     }},
    {"Help", {{"Classic Help", MenuCommand::Help, false}}},
  };
}

MenuState pressTitle(const MenuState& s, std::size_t menu) {
  if (s.open == menu) return {};
  return {menu, std::nullopt};
}

MenuState hoverTitle(const MenuState& s, std::size_t menu) {
  if (!s.open || s.open == menu) return s;
  return {menu, std::nullopt};
}

MenuState hoverItem(const MenuState& s, std::size_t item, bool over) {
  if (!s.open) return s;
  if (over) return {s.open, item};
  if (s.lit == item) return {s.open, std::nullopt};
  return s;
}

}  // namespace glim::classic
