#include <glim/shell/Clipboard.h>
#include <glim/shell/TextKeys.h>
#include <glim/toolkit.h>
#include <glim/toolkit/host/EditMenu.h>
#include <glim/toolkit/host/TextInput.h>

#if GLIM_CUSTOM_SHELL
#include <glim/shell/Window.h>
#endif

#include <cstdlib>
#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

// The clipboard's rules have one home, the toolkit's text action step: a
// secure field never copies, cut deletes only what the clipboard took, and
// paste inserts only text the clipboard gave. One table runs through the
// shell's path and the edit menu's; a shell that decides any of it alone
// sends something other than the one plain clipboard op it was asked for.

namespace {

namespace sh = glim::shell;
namespace tk = glim::toolkit;
using tk::TextAction;

int failures = 0;

void expect(bool ok, const std::string& what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
}

struct Board {
  sh::ClipboardText clipboard;
  sh::ClipboardText primary;
  sh::ClipboardStatus write = sh::ClipboardStatus::Ok;
};

Board board;

sh::ClipboardText readBoard(sh::ClipboardSource source) {
  return source == sh::ClipboardSource::Primary ? board.primary : board.clipboard;
}

sh::ClipboardStatus writeBoard(std::string_view text) {
  if (board.write == sh::ClipboardStatus::Ok)
    board.clipboard = {sh::ClipboardStatus::Ok, std::string(text)};
  return board.write;
}

constexpr tk::host::ClipboardAccess kBoard{readBoard, writeBoard};

const sh::ClipboardText kOld{sh::ClipboardStatus::Ok, "old"};
const sh::ClipboardText kEmpty{sh::ClipboardStatus::Empty, ""};

struct Row {
  const char* name;
  TextAction action;
  sh::ClipboardSource source = sh::ClipboardSource::Clipboard;
  bool secure = false;
  tk::TextRange selection{0, 5};
  Board before;
  std::string text;
  std::string clipboard;
};

const Row kRows[] = {
  {.name = "copy takes the selection",
   .action = TextAction::Copy,
   .before = {.clipboard = kOld},
   .text = "hello",
   .clipboard = "hello"},
  {.name = "a secure field never copies",
   .action = TextAction::Copy,
   .secure = true,
   .before = {.clipboard = kOld},
   .text = "hello",
   .clipboard = "old"},
  {.name = "copy without a selection takes nothing",
   .action = TextAction::Copy,
   .selection = {5, 0},
   .before = {.clipboard = kOld},
   .text = "hello",
   .clipboard = "old"},
  {.name = "cut moves the selection",
   .action = TextAction::Cut,
   .before = {.clipboard = kOld},
   .text = "",
   .clipboard = "hello"},
  {.name = "a secure field never cuts",
   .action = TextAction::Cut,
   .secure = true,
   .before = {.clipboard = kOld},
   .text = "hello",
   .clipboard = "old"},
  {.name = "a refused cut deletes nothing",
   .action = TextAction::Cut,
   .before = {.clipboard = kOld, .write = sh::ClipboardStatus::Unsupported},
   .text = "hello",
   .clipboard = "old"},
  {.name = "paste inserts the clipboard's text",
   .action = TextAction::Paste,
   .selection = {5, 0},
   .before = {.clipboard = {sh::ClipboardStatus::Ok, "xy"}},
   .text = "helloxy",
   .clipboard = "xy"},
  {.name = "an empty clipboard pastes nothing",
   .action = TextAction::Paste,
   .selection = {5, 0},
   .before = {.clipboard = kEmpty},
   .text = "hello",
   .clipboard = ""},
  {.name = "no clipboard pastes nothing",
   .action = TextAction::Paste,
   .selection = {5, 0},
   .before = {.clipboard = {sh::ClipboardStatus::Unsupported, "x"}},
   .text = "hello",
   .clipboard = "x"},
  {.name = "a primary paste reads the primary selection",
   .action = TextAction::Paste,
   .source = sh::ClipboardSource::Primary,
   .selection = {5, 0},
   .before =
     {.clipboard = {sh::ClipboardStatus::Ok, "xy"}, .primary = {sh::ClipboardStatus::Ok, "pp"}},
   .text = "hellopp",
   .clipboard = "xy"},
  {.name = "an empty primary selection pastes nothing",
   .action = TextAction::Paste,
   .source = sh::ClipboardSource::Primary,
   .selection = {5, 0},
   .before = {.clipboard = {sh::ClipboardStatus::Ok, "xy"}, .primary = kEmpty},
   .text = "hello",
   .clipboard = "xy"},
};

sh::TextInputOp shellOp(TextAction action) {
  switch (action) {
    case TextAction::Cut:
      return sh::TextInputOp::Cut;
    case TextAction::Copy:
      return sh::TextInputOp::Copy;
    default:
      return sh::TextInputOp::Paste;
  }
}

// The chord that asks for the row's action; none for a primary paste,
// which a middle click sends as an op.
std::optional<sh::TextKeyChord> chord(const Row& row) {
  if (row.source == sh::ClipboardSource::Primary) return std::nullopt;
  const sh::TextKey key = row.action == TextAction::Cut    ? sh::TextKey::X
                          : row.action == TextAction::Copy ? sh::TextKey::C
                                                           : sh::TextKey::V;
  return sh::TextKeyChord{.key = key, .ctrl = true};
}

// What a shell sends for the row: the key chord's change, else the op.
sh::TextInputChange shellChange(const Row& row) {
  const sh::TextInputChange op{.op = shellOp(row.action), .source = row.source};
  const std::optional<sh::TextKeyChord> keys = chord(row);
  if (!keys) return op;
  const std::optional<sh::TextInputChange> change = sh::textKeyCommand(*keys, false);
  expect(change.has_value(), "the clipboard chord is a command");
  return change.value_or(op);
}

using Path =
  std::function<void(tk::Screen&, const tk::Block&, const tk::Box&, const Row&, const tk::Engine&)>;

void runTable(const char* path, const Path& run) {
  for (const Row& row : kRows) {
    tk::Store store;
    tk::Engine e;
    e.store = store;
    tk::State<tk::TextEdit> value =
      tk::rootScope(e).state("field", tk::TextEdit{.text = "hello", .selection = row.selection});
    const tk::Block tree =
      tk::textField({.value = value, .width = 200, .rules = {.secure = row.secure}});
    const tk::Box box = e.place(tree, {0, 300, 0, 100});
    tk::Screen screen;
    screen.focus = 0;
    board = row.before;
    run(screen, tree, box, row, e);
    const std::string what = std::string(path) + ": " + row.name;
    expect(value->text == row.text, what + " (field)");
    expect(board.clipboard.text == row.clipboard, what + " (clipboard)");
  }
}

void menuPath() {
  runTable(
    "menu",
    [](tk::Screen& s, const tk::Block& t, const tk::Box& b, const Row& row, const tk::Engine& e) {
      tk::host::runEditAction(s, t, b, row.action, e, kBoard, row.source);
    }
  );
}

void hostPath() {
  runTable(
    "shell",
    [](tk::Screen& s, const tk::Block& t, const tk::Box& b, const Row& row, const tk::Engine& e) {
      tk::host::applyTextInput(s, t, b, shellChange(row), e, kBoard);
    }
  );
}

#if GLIM_CUSTOM_SHELL
// The custom shell forwards the one op it was asked for, whatever the
// field or the clipboard; the host applies the rules.
void customShellPath() {
  runTable(
    "custom shell",
    [](tk::Screen& s, const tk::Block& t, const tk::Box& b, const Row& row, const tk::Engine& e) {
      sh::Window window;
      int sent = 0;
      window.setTextInputCallback([&](const sh::TextInputChange& change) {
        ++sent;
        expect(
          change.op == shellOp(row.action) && change.source == row.source,
          std::string("custom shell sends the op: ") + row.name
        );
        tk::host::applyTextInput(s, t, b, change, e, kBoard);
      });
      window.setTextInput(tk::host::shellTextInput(s.textFocus(t, b, e)));
      const std::optional<sh::TextKeyChord> keys = chord(row);
      if (keys) {
        expect(window.injectKey(*keys), "custom shell takes the chord");
      } else {
        expect(window.injectText(shellChange(row)), "custom shell takes the paste");
      }
      expect(sent == 1, std::string("custom shell sends one op: ") + row.name);
    }
  );
}
#endif

}  // namespace

int main() {
  menuPath();
  hostPath();
#if GLIM_CUSTOM_SHELL
  customShellPath();
#endif
  // The shell's view of the field carries what copy would take, decided by
  // the toolkit: never a secure field's text, nor an empty selection.
  const auto copyable = [](tk::TextRules rules, tk::TextRange selection) {
    return tk::host::shellTextInput(tk::TextFocus{
                                      .edit = {.text = "a你b", .selection = selection},
                                      .rules = rules,
                                    })
      .copyable;
  };
  expect(copyable({}, {1, 3}) == "你", "copyable is the selection");
  expect(!copyable({.secure = true}, {1, 3}), "a secure field has nothing copyable");
  expect(!copyable({}, {1, 0}), "an empty selection has nothing copyable");
  if (failures != 0) return EXIT_FAILURE;
  std::cout << "clipboard rules ok\n";
  return EXIT_SUCCESS;
}
