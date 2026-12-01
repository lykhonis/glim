#pragma once

#include <glim/shell/Clipboard.h>
#include <glim/toolkit/Block.h>
#include <glim/toolkit/Screen.h>
#include <glim/toolkit/TextEdit.h>

#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace glim::toolkit::host {

struct ClipboardAccess {
  shell::ClipboardText (*read)(shell::ClipboardSource) = shell::readClipboard;
  shell::ClipboardStatus (*write)(std::string_view) = shell::writeClipboard;
};

// The actions for the focused field, fixed when the menu opens.
std::vector<TextAction> editMenuActions(
  const Screen& screen,
  const Block& tree,
  const Box& box,
  const Engine& engine,
  const ClipboardAccess& clipboard = {}
);
// Carries out a pick on the focused field, pasting from source; true when
// the field changed.
bool runEditAction(
  Screen& screen,
  const Block& tree,
  const Box& box,
  TextAction action,
  const Engine& engine,
  const ClipboardAccess& clipboard = {},
  shell::ClipboardSource source = shell::ClipboardSource::Clipboard
);
// The tree with the edit menu over it while screen.menuAt is set.
Block withEditMenu(
  Block tree,
  const Screen& screen,
  const std::vector<TextAction>& actions,
  std::function<void(TextAction)> pick
);

// Engine service: run() provides one; empty offscreen. An app's own edit
// menu: what the field last focused takes now, and a pick for it.
struct EditCommands {
  std::function<std::vector<TextAction>()> available;
  std::function<void(TextAction)> pick;
};

// The run's EditCommands, or an empty one outside run().
EditCommands editCommands(const Engine& engine);

// Edit menus' routing, as the host loop runs it. A press on a menu moves
// focus to the menu, so picks remember their field: the field last
// focused for an app's menu, the one it opened on for the context menu.
// A pick waits until the press that chose it is done.
class EditRouter {
 public:
  explicit EditRouter(ClipboardAccess clipboard = {}) : clipboard_(clipboard) {}
  // Notes the focused field, if it edits text, after the screen changed;
  // else checks again the field last noted, which offers nothing once gone.
  void noteFocus(const Screen& screen, const Block& tree, const Box& box, const Engine& engine);
  void pick(TextAction action, int field);
  // Bound to this router, which must outlive them.
  EditCommands commands();
  // Runs the waiting pick on its field, focused again; true when the
  // field changed.
  bool runPending(
    Screen& screen, const std::function<std::pair<Block, Box>()>& build, const Engine& engine
  );

 private:
  ClipboardAccess clipboard_;
  int field_ = -1;
  std::optional<TextFocus> focus_;
  std::optional<std::pair<TextAction, int>> pending_;
};

}  // namespace glim::toolkit::host
