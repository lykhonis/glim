#pragma once

// The menu bar's rules as plain values: its menus and their items,
// which items are enabled, and which menu is open with which item lit.

#include <glim/toolkit/TextEdit.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace glim::classic {

enum class MenuCommand : std::uint8_t {
  About,
  Quit,
  NewNote,
  Save,
  Undo,
  Redo,
  Cut,
  Copy,
  Paste,
  SelectAll,
  ShowFonts,
  Minimize,
  Zoom,
  Help,
};

struct MenuItem {
  std::string label;
  MenuCommand command = MenuCommand::About;
  bool enabled = false;
  bool lit = false;
};

struct Menu {
  std::string title;
  std::vector<MenuItem> items;
};

// What the menus can do now: the focused field's edit actions, and
// whether the app can quit.
struct MenuAbilities {
  std::vector<toolkit::TextAction> edits;
  bool quit = false;
};

struct MenuState {
  std::optional<std::size_t> open;
  std::optional<std::size_t> lit;
  bool operator==(const MenuState&) const = default;
};

// Notes, File, Edit, Format, Window and Help, in bar order, with the
// open menu's item lit when it is enabled.
std::vector<Menu> menuBarMenus(
  const MenuAbilities& can, const MenuState& state
);

// The edit action a command runs on the focused field, if it is one.
std::optional<toolkit::TextAction> editAction(MenuCommand command);

// A press on a title opens its menu, or closes it when already open.
MenuState pressTitle(const MenuState& s, std::size_t menu);
// While a menu is open, moving onto another title opens that one.
MenuState hoverTitle(const MenuState& s, std::size_t menu);
// The pointer over an item lights it; leaving it puts it out.
MenuState hoverItem(const MenuState& s, std::size_t item, bool over);

}  // namespace glim::classic
