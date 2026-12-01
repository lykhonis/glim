#include <glim/toolkit/host/TextInput.h>

namespace glim::toolkit::host {

namespace {

std::variant<TextOp, TextAction> toolkitOp(shell::TextInputOp op) {
  switch (op) {
    case shell::TextInputOp::Insert:
      return TextOp::Insert;
    case shell::TextInputOp::Mark:
      return TextOp::Mark;
    case shell::TextInputOp::Unmark:
      return TextOp::Unmark;
    case shell::TextInputOp::DeleteBackward:
      return TextOp::DeleteBackward;
    case shell::TextInputOp::MoveLeft:
      return TextOp::MoveLeft;
    case shell::TextInputOp::MoveRight:
      return TextOp::MoveRight;
    case shell::TextInputOp::SelectAll:
      return TextOp::SelectAll;
    case shell::TextInputOp::DeleteForward:
      return TextOp::DeleteForward;
    case shell::TextInputOp::SelectWord:
      return TextOp::SelectWord;
    case shell::TextInputOp::Undo:
      return TextOp::Undo;
    case shell::TextInputOp::Redo:
      return TextOp::Redo;
    case shell::TextInputOp::Select:
      return TextOp::Select;
    case shell::TextInputOp::Cut:
      return TextAction::Cut;
    case shell::TextInputOp::Copy:
      return TextAction::Copy;
    case shell::TextInputOp::Paste:
      return TextAction::Paste;
  }
  return TextOp::Insert;
}

TextUnit toolkitUnit(shell::TextInputUnit unit) {
  switch (unit) {
    case shell::TextInputUnit::Character:
      return TextUnit::Character;
    case shell::TextInputUnit::Word:
      return TextUnit::Word;
    case shell::TextInputUnit::Line:
      return TextUnit::Line;
    case shell::TextInputUnit::Document:
      return TextUnit::Document;
  }
  return TextUnit::Character;
}

}  // namespace

shell::TextInputState shellTextInput(const std::optional<TextFocus>& focus) {
  if (!focus) return {};
  const TextEdit& e = focus->edit;
  const TextRules& rules = focus->rules;
  const auto shown = [&](TextRange r) {
    const TextRange m = shownRange(e.text, r, rules);
    return shell::TextInputRange{m.start, m.length};
  };
  shell::TextInputState s;
  s.active = true;
  s.secure = rules.secure;
  s.text = shownText(e.text, rules);
  s.selection = shown(e.selection);
  s.copyable = copyText(e, rules);
  if (e.marked) s.marked = shown(*e.marked);
  const Box& c = focus->caret;
  s.caret = {{c.x, c.y}, {c.w, c.h}};
  const Box& f = focus->field;
  s.field = {{f.x, f.y}, {f.w, f.h}};
  for (const TextStop& stop : focus->stops) {
    s.stops.push_back({shownOffset(e.text, stop.at, rules), stop.x});
  }
  return s;
}

TextInputEdit toolkitText(const shell::TextInputChange& change) {
  const std::variant<TextOp, TextAction> op = toolkitOp(change.op);
  if (const TextAction* action = std::get_if<TextAction>(&op)) return *action;
  return TextChange{
    .op = std::get<TextOp>(op),
    .text = change.text,
    .selection = {change.selection.start, change.selection.length},
    .unit = toolkitUnit(change.unit),
    .extend = change.extend,
  };
}

bool applyTextInput(
  Screen& screen,
  const Block& tree,
  const Box& box,
  const shell::TextInputChange& change,
  const Engine& engine,
  const ClipboardAccess& clipboard
) {
  const TextInputEdit edit = toolkitText(change);
  if (const TextAction* action = std::get_if<TextAction>(&edit)) {
    return runEditAction(screen, tree, box, *action, engine, clipboard, change.source);
  }
  return screen.text(tree, box, std::get<TextChange>(edit), engine);
}

}  // namespace glim::toolkit::host
