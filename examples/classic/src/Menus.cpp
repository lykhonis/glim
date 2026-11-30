#include "Menus.h"

#include <glim/toolkit/EditMenu.h>

#include <algorithm>
#include <array>
#include <string>
#include <utility>

namespace glim::classic {

using toolkit::TextAction;

namespace {

constexpr std::array<std::pair<MenuCommand, TextAction>, 6>
  kEditCommands{{
    {MenuCommand::Undo, TextAction::Undo},
    {MenuCommand::Redo, TextAction::Redo},
    {MenuCommand::Cut, TextAction::Cut},
    {MenuCommand::Copy, TextAction::Copy},
    {MenuCommand::Paste, TextAction::Paste},
    {MenuCommand::SelectAll, TextAction::SelectAll},
  }};

}  // namespace

std::optional<TextAction> editAction(MenuCommand command) {
  for (const auto& [c, a] : kEditCommands)
    if (c == command) return a;
  return std::nullopt;
}

std::vector<Menu> menuBarMenus(
  const MenuAbilities& can, const MenuState& state
) {
  std::vector<MenuItem> edits;
  for (const auto& [command, action] : kEditCommands) {
    const bool on =
      std::find(can.edits.begin(), can.edits.end(), action) !=
      can.edits.end();
    edits.push_back(
      {std::string(toolkit::textActionLabel(action)), command, on}
    );
  }
  std::vector<Menu> menus{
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
    {"Edit", std::move(edits)},
    {"Format", {{"Show Fonts", MenuCommand::ShowFonts, false}}},
    {"Window",
     {
       {"Minimize", MenuCommand::Minimize, false},
       {"Zoom", MenuCommand::Zoom, false},
     }},
    {"Help", {{"Classic Help", MenuCommand::Help, false}}},
  };
  if (state.open && state.lit && *state.open < menus.size()) {
    std::vector<MenuItem>& items = menus[*state.open].items;
    if (*state.lit < items.size()) {
      MenuItem& item = items[*state.lit];
      item.lit = item.enabled;
    }
  }
  return menus;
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
