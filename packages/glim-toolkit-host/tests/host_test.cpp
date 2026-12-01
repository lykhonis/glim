#include <glim/paint/Software.h>
#include <glim/shell/Clipboard.h>
#include <glim/shell/ImeEdits.h>
#include <glim/shell/TextCommands.h>
#include <glim/shell/TextKeys.h>
#include <glim/shell/Utf16.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <glim/toolkit.h>
#include <glim/toolkit/host/A11y.h>
#include <glim/toolkit/host/Codec.h>
#include <glim/toolkit/host/Crash.h>
#include <glim/toolkit/host/Drive.h>
#include <glim/toolkit/host/EditMenu.h>
#include <glim/toolkit/host/Embedded.h>
#include <glim/toolkit/host/FrameClock.h>
#include <glim/toolkit/host/Host.h>
#include <glim/toolkit/host/Paint.h>
#include <glim/toolkit/host/Power.h>
#include <glim/toolkit/host/Present.h>
#include <glim/toolkit/host/Probe.h>
#include <glim/toolkit/host/SeatView.h>
#include <glim/toolkit/host/Startup.h>
#include <glim/toolkit/host/Telemetry.h>
#include <glim/toolkit/host/TextInput.h>
#include <glim/trace.h>

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <typeinfo>
#include <utility>
#include <vector>

namespace {

struct LogEmbedder final : glim::toolkit::host::Embedder {
  std::string log;
  void attach(const glim::paint::SlotPlacement& p) override { log += "a" + std::to_string(p.id); }
  void place(const glim::paint::SlotPlacement& p) override { log += "p" + std::to_string(p.id); }
  void detach(std::uint32_t id) override { log += "d" + std::to_string(id); }
};

// Custom element that paints its own effects: a shadow whose caster is
// hidden (opacity 0) and an additive glow, both through the AnySink.
struct FxCard {
  static constexpr const char* kKind = "FxCard";
  glim::toolkit::Box place(glim::toolkit::Constraints c, const glim::toolkit::Engine&) const {
    return glim::toolkit::resolveSize(60.f, 40.f, c);
  }
  void record(const glim::toolkit::Box& box, glim::toolkit::Rec& rec) const {
    rec.push(kKind, box);
  }
  void
  paint(const glim::toolkit::Box& b, glim::toolkit::AnySink& sink, const glim::toolkit::Engine&)
    const {
    sink.pushShadow(6.f, 8.f, 8.f, 0x000000ffu, 0.f, 0.f);
    sink.fillRounded(b, 4, 0xff0000ffu);
    sink.pop();
    glim::toolkit::glow(sink, b, 10, 0x00ff00ffu);
  }
};

glim::toolkit::Block fxScene() {
  using namespace glim::toolkit;
  return column(
    gap(0),
    pad(40),
    column(
      shadow({.sigma = 6.f, .offsetY = 0.f, .color = 0x000000ffu, .opacity = 0.5f}),
      finish(FxCard{})
    )
  );
}

// Advertises a screen reader's steps and ignores them: the bug the a11y
// contract finds.
struct Deaf {
  const char* kind() const { return "Deaf"; }
  glim::toolkit::Box place(glim::toolkit::Constraints c, const glim::toolkit::Engine&) const {
    return glim::toolkit::resolveSize(60.0f, 20.0f, c);
  }
  bool handleAt(const glim::toolkit::Box&, const glim::toolkit::Event& ev) const {
    return ev.is<glim::toolkit::PointerDown>() || ev.is<glim::toolkit::PointerUp>();
  }
  glim::toolkit::A11yTraits a11yTraits() const {
    return {
      .role = glim::toolkit::A11yRole::Slider,
      .actions = {glim::toolkit::A11yAction::Increment, glim::toolkit::A11yAction::Decrement},
    };
  }
};

// Counts taps and screen-reader steps, the input performA11y stands for.
struct Knob {
  int* taps;
  int* value;
  const char* kind() const { return "Knob"; }
  glim::toolkit::Box place(glim::toolkit::Constraints c, const glim::toolkit::Engine&) const {
    return glim::toolkit::resolveSize(60.0f, 20.0f, c);
  }
  bool handleAt(const glim::toolkit::Box&, const glim::toolkit::Event& ev) const {
    if (ev.is<glim::toolkit::PointerUp>()) ++*taps;
    if (auto a = ev.as<glim::toolkit::Adjust>()) *value += a->get().step;
    return ev.is<glim::toolkit::PointerDown>() || ev.is<glim::toolkit::PointerUp>() ||
           ev.is<glim::toolkit::Adjust>();
  }
};

}  // namespace

int main() {
  using glim::shell::Key;
  using glim::toolkit::host::mapKey;

  // Hover between two frames coalesces: a burst of moves costs one build
  // and one dispatch at the latest point; a leave needs no tree.
  {
    using namespace glim::toolkit;
    std::vector<std::optional<glim::Vec2>> heard;
    int builds = 0;
    const auto build = [&] {
      ++builds;
      Block tree =
        column(pad(10), hover([&](std::optional<glim::Vec2> at) { heard.push_back(at); }));
      const Box box = place(tree, {0, 100, 0, 100});
      return std::pair<Block, Box>(std::move(tree), box);
    };
    Screen screen;
    host::HoverQueue queue;
    assert(!queue.flush(screen, build, Engine{}) && builds == 0);
    for (int i = 0; i < 8; ++i) queue.move({static_cast<float>(i), 3.0f});
    assert(queue.flush(screen, build, Engine{}));
    assert(builds == 1 && heard.size() == 1 && heard.back()->x == 7.0f);
    assert(!queue.flush(screen, build, Engine{}) && builds == 1);
    queue.move({4, 4});
    queue.leave();
    assert(queue.flush(screen, build, Engine{}));
    assert(builds == 1 && heard.size() == 2 && !heard.back());
    queue.leave();
    queue.move({5, 5});
    assert(queue.flush(screen, build, Engine{}) && builds == 2 && heard.back()->x == 5.0f);
  }

  // Text input maps both ways: the focused field out, platform changes in.
  {
    using glim::shell::TextInputOp;
    using glim::toolkit::TextOp;
    assert(!glim::toolkit::host::shellTextInput(std::nullopt).active);
    const glim::toolkit::TextFocus focus{
      .edit = {.text = "ab", .selection = {1, 0}, .marked = glim::toolkit::TextRange{0, 1}},
      .field = {10, 20, 200, 26},
      .caret = {18, 26, 2, 14},
    };
    const glim::shell::TextInputState s = glim::toolkit::host::shellTextInput(focus);
    assert(s.active && s.text == "ab" && s.selection.start == 1 && s.marked->length == 1);
    assert(s.caret.origin.x == 18 && s.caret.origin.y == 26 && s.caret.size.y == 14);
    assert(s.field.origin.x == 10 && s.field.origin.y == 20 && s.field.size.x == 200);
    glim::shell::TextInputState moved = s;
    moved.field.origin.y += 1;
    assert(!glim::shell::sameTextInput(s, moved));
    const auto toolkitChange = [](const glim::shell::TextInputChange& change) {
      return std::get<glim::toolkit::TextChange>(glim::toolkit::host::toolkitText(change));
    };
    const glim::toolkit::TextChange c =
      toolkitChange({.op = TextInputOp::Mark, .text = "ni", .selection = {2, 0}});
    assert(c.op == TextOp::Mark && c.text == "ni" && c.selection.start == 2);
    assert(toolkitChange({.op = TextInputOp::MoveRight}).op == TextOp::MoveRight);
    for (const auto& [shellOp, op] :
         {std::pair{TextInputOp::Insert, TextOp::Insert},
          std::pair{TextInputOp::Unmark, TextOp::Unmark},
          std::pair{TextInputOp::DeleteBackward, TextOp::DeleteBackward},
          std::pair{TextInputOp::MoveLeft, TextOp::MoveLeft},
          std::pair{TextInputOp::SelectAll, TextOp::SelectAll},
          std::pair{TextInputOp::DeleteForward, TextOp::DeleteForward},
          std::pair{TextInputOp::SelectWord, TextOp::SelectWord},
          std::pair{TextInputOp::Undo, TextOp::Undo},
          std::pair{TextInputOp::Redo, TextOp::Redo},
          std::pair{TextInputOp::Select, TextOp::Select}}) {
      assert(toolkitChange({.op = shellOp}).op == op);
    }
    // The clipboard ops become the toolkit's actions, which own their rules.
    for (const auto& [shellOp, action] :
         {std::pair{TextInputOp::Cut, glim::toolkit::TextAction::Cut},
          std::pair{TextInputOp::Copy, glim::toolkit::TextAction::Copy},
          std::pair{TextInputOp::Paste, glim::toolkit::TextAction::Paste}}) {
      assert(
        std::get<glim::toolkit::TextAction>(glim::toolkit::host::toolkitText({.op = shellOp})) ==
        action
      );
    }
    const glim::toolkit::TextChange word = toolkitChange(
      {.op = TextInputOp::MoveLeft, .unit = glim::shell::TextInputUnit::Word, .extend = true}
    );
    assert(word.unit == glim::toolkit::TextUnit::Word && word.extend);
    assert(
      toolkitChange({.unit = glim::shell::TextInputUnit::Line}).unit ==
        glim::toolkit::TextUnit::Line &&
      toolkitChange({.unit = glim::shell::TextInputUnit::Document}).unit ==
        glim::toolkit::TextUnit::Document
    );

    // Cocoa command names map onto commands; unknown ones pass through.
    using glim::shell::TextInputUnit;
    {
      using O = TextInputOp;
      using U = TextInputUnit;
      struct Expected {
        const char* name;
        TextInputOp op;
        TextInputUnit unit;
        bool extend;
      };
      static constexpr Expected kExpected[] = {
        {"deleteBackward:", O::DeleteBackward, U::Character, false},
        {"deleteBackwardByDecomposingPreviousCharacter:", O::DeleteBackward, U::Character, false},
        {"deleteForward:", O::DeleteForward, U::Character, false},
        {"deleteWordBackward:", O::DeleteBackward, U::Word, false},
        {"deleteWordForward:", O::DeleteForward, U::Word, false},
        {"deleteToBeginningOfLine:", O::DeleteBackward, U::Line, false},
        {"deleteToEndOfLine:", O::DeleteForward, U::Line, false},
        {"deleteToBeginningOfParagraph:", O::DeleteBackward, U::Line, false},
        {"deleteToEndOfParagraph:", O::DeleteForward, U::Line, false},
        {"moveLeft:", O::MoveLeft, U::Character, false},
        {"moveRight:", O::MoveRight, U::Character, false},
        {"moveBackward:", O::MoveLeft, U::Character, false},
        {"moveForward:", O::MoveRight, U::Character, false},
        {"moveWordLeft:", O::MoveLeft, U::Word, false},
        {"moveWordRight:", O::MoveRight, U::Word, false},
        {"moveWordBackward:", O::MoveLeft, U::Word, false},
        {"moveWordForward:", O::MoveRight, U::Word, false},
        {"moveToLeftEndOfLine:", O::MoveLeft, U::Line, false},
        {"moveToRightEndOfLine:", O::MoveRight, U::Line, false},
        {"moveToBeginningOfLine:", O::MoveLeft, U::Line, false},
        {"moveToEndOfLine:", O::MoveRight, U::Line, false},
        {"moveToBeginningOfParagraph:", O::MoveLeft, U::Line, false},
        {"moveToEndOfParagraph:", O::MoveRight, U::Line, false},
        {"moveUp:", O::MoveLeft, U::Document, false},
        {"moveDown:", O::MoveRight, U::Document, false},
        {"moveToBeginningOfDocument:", O::MoveLeft, U::Document, false},
        {"moveToEndOfDocument:", O::MoveRight, U::Document, false},
        {"moveLeftAndModifySelection:", O::MoveLeft, U::Character, true},
        {"moveRightAndModifySelection:", O::MoveRight, U::Character, true},
        {"moveBackwardAndModifySelection:", O::MoveLeft, U::Character, true},
        {"moveForwardAndModifySelection:", O::MoveRight, U::Character, true},
        {"moveWordLeftAndModifySelection:", O::MoveLeft, U::Word, true},
        {"moveWordRightAndModifySelection:", O::MoveRight, U::Word, true},
        {"moveWordBackwardAndModifySelection:", O::MoveLeft, U::Word, true},
        {"moveWordForwardAndModifySelection:", O::MoveRight, U::Word, true},
        {"moveToLeftEndOfLineAndModifySelection:", O::MoveLeft, U::Line, true},
        {"moveToRightEndOfLineAndModifySelection:", O::MoveRight, U::Line, true},
        {"moveToBeginningOfLineAndModifySelection:", O::MoveLeft, U::Line, true},
        {"moveToEndOfLineAndModifySelection:", O::MoveRight, U::Line, true},
        {"moveParagraphBackwardAndModifySelection:", O::MoveLeft, U::Line, true},
        {"moveParagraphForwardAndModifySelection:", O::MoveRight, U::Line, true},
        {"moveUpAndModifySelection:", O::MoveLeft, U::Document, true},
        {"moveDownAndModifySelection:", O::MoveRight, U::Document, true},
        {"moveToBeginningOfDocumentAndModifySelection:", O::MoveLeft, U::Document, true},
        {"moveToEndOfDocumentAndModifySelection:", O::MoveRight, U::Document, true},
        {"selectAll:", O::SelectAll, U::Character, false},
        {"selectWord:", O::SelectWord, U::Character, false},
        {"undo:", O::Undo, U::Character, false},
        {"redo:", O::Redo, U::Character, false},
      };
      static_assert(std::size(kExpected) == 49);
      for (const Expected& e : kExpected) {
        const auto c = glim::shell::textCommand(e.name);
        assert(c && c->op == e.op && c->unit == e.unit && c->extend == e.extend);
        assert(c->text.empty() && c->selection.start == 0 && c->selection.length == 0);
      }
      assert(!glim::shell::textCommand("insertNewline:") && !glim::shell::textCommand("bogus:"));
    }

    // PC key chords (Wayland, Android hardware keys, custom hosts) map onto
    // the same changes, or onto the clipboard; every entry is checked.
    {
      using glim::shell::TextKey;
      using glim::shell::TextKeyChord;
      using O = TextInputOp;
      using U = TextInputUnit;
      struct Change {
        TextKeyChord chord;
        O op;
        U unit;
        bool extend;
      };
      const Change changes[] = {
        {{.key = TextKey::Left}, O::MoveLeft, U::Character, false},
        {{.key = TextKey::Right}, O::MoveRight, U::Character, false},
        {{.key = TextKey::Left, .shift = true}, O::MoveLeft, U::Character, true},
        {{.key = TextKey::Right, .shift = true}, O::MoveRight, U::Character, true},
        {{.key = TextKey::Left, .ctrl = true}, O::MoveLeft, U::Word, false},
        {{.key = TextKey::Right, .ctrl = true}, O::MoveRight, U::Word, false},
        {{.key = TextKey::Left, .shift = true, .ctrl = true}, O::MoveLeft, U::Word, true},
        {{.key = TextKey::Right, .shift = true, .ctrl = true}, O::MoveRight, U::Word, true},
        {{.key = TextKey::Home}, O::MoveLeft, U::Line, false},
        {{.key = TextKey::End}, O::MoveRight, U::Line, false},
        {{.key = TextKey::Home, .shift = true}, O::MoveLeft, U::Line, true},
        {{.key = TextKey::End, .shift = true}, O::MoveRight, U::Line, true},
        {{.key = TextKey::Home, .ctrl = true}, O::MoveLeft, U::Document, false},
        {{.key = TextKey::End, .ctrl = true}, O::MoveRight, U::Document, false},
        {{.key = TextKey::Home, .shift = true, .ctrl = true}, O::MoveLeft, U::Document, true},
        {{.key = TextKey::End, .shift = true, .ctrl = true}, O::MoveRight, U::Document, true},
        {{.key = TextKey::Backspace}, O::DeleteBackward, U::Character, false},
        {{.key = TextKey::Backspace, .shift = true}, O::DeleteBackward, U::Character, false},
        {{.key = TextKey::Delete}, O::DeleteForward, U::Character, false},
        {{.key = TextKey::Backspace, .ctrl = true}, O::DeleteBackward, U::Word, false},
        {{.key = TextKey::Delete, .ctrl = true}, O::DeleteForward, U::Word, false},
        {{.key = TextKey::A, .ctrl = true}, O::SelectAll, U::Character, false},
        {{.key = TextKey::Z, .ctrl = true}, O::Undo, U::Character, false},
        {{.key = TextKey::Y, .ctrl = true}, O::Redo, U::Character, false},
        {{.key = TextKey::Z, .shift = true, .ctrl = true}, O::Redo, U::Character, false},
      };
      const auto changesTo = [](const Change& c, bool multiline) {
        const std::optional<glim::shell::TextInputChange> got =
          glim::shell::textKeyCommand(c.chord, multiline);
        assert(got && got->op == c.op && got->unit == c.unit && got->extend == c.extend);
      };
      for (const Change& c : changes) {
        changesTo(c, false);
        changesTo(c, true);
      }
      // Only a multi-line field takes Up and Down, as its start and end
      // until fields move by line; a single-line field leaves them to focus.
      const Change vertical[] = {
        {{.key = TextKey::Up}, O::MoveLeft, U::Document, false},
        {{.key = TextKey::Down}, O::MoveRight, U::Document, false},
        {{.key = TextKey::Up, .shift = true}, O::MoveLeft, U::Document, true},
        {{.key = TextKey::Down, .shift = true}, O::MoveRight, U::Document, true},
        {{.key = TextKey::Up, .ctrl = true}, O::MoveLeft, U::Document, false},
        {{.key = TextKey::Down, .shift = true, .ctrl = true}, O::MoveRight, U::Document, true},
      };
      for (const Change& c : vertical) {
        changesTo(c, true);
        assert(!glim::shell::textKeyCommand(c.chord, false));
      }
      struct Clip {
        TextKeyChord chord;
        O op;
      };
      const Clip clips[] = {
        {{.key = TextKey::X, .ctrl = true}, O::Cut},
        {{.key = TextKey::C, .ctrl = true}, O::Copy},
        {{.key = TextKey::V, .ctrl = true}, O::Paste},
        {{.key = TextKey::Delete, .shift = true}, O::Cut},
        {{.key = TextKey::Insert, .ctrl = true}, O::Copy},
        {{.key = TextKey::Insert, .shift = true}, O::Paste},
      };
      for (const Clip& c : clips) {
        for (const bool multiline : {false, true}) {
          const std::optional<glim::shell::TextInputChange> got =
            glim::shell::textKeyCommand(c.chord, multiline);
          assert(got && got->op == c.op && got->source == glim::shell::ClipboardSource::Clipboard);
        }
      }
      // Plain letters type through the IME; AltGr chords type characters.
      const TextKeyChord pass[] = {
        {.key = TextKey::A},
        {.key = TextKey::Z, .shift = true},
        {.key = TextKey::Insert},
        {.key = TextKey::C, .ctrl = true, .alt = true},
        {.key = TextKey::Left, .alt = true},
      };
      for (const TextKeyChord& c : pass) {
        assert(!glim::shell::textKeyCommand(c, false) && !glim::shell::textKeyCommand(c, true));
      }
    }

    // UTF-16 units, as UIKit, Android and the browser count, map to UTF-8
    // bytes and back: 你 is 3 bytes and 1 unit, 😀 is 4 bytes and 2 units.
    {
      const std::string s = "a你😀b";
      assert(glim::shell::utf16Units(s, 0) == 0 && glim::shell::utf16Units(s, 4) == 2);
      assert(glim::shell::utf16Units(s, 8) == 4 && glim::shell::utf16Units(s, 99) == 5);
      assert(glim::shell::utf16Byte(s, 2) == 4 && glim::shell::utf16Byte(s, 4) == 8);
      assert(glim::shell::utf16Byte(s, 5) == 9 && glim::shell::utf16Byte(s, 99) == 9);
      const glim::shell::TextInputRange r = glim::shell::utf16Bytes(s, 1, 1);
      assert(r.start == 1 && r.length == 3);
      // Text cut mid code point never maps past its end.
      const std::string cut = "a\xE4";
      assert(glim::shell::utf16Byte(cut, 5) == 2 && glim::shell::utf16Units(cut, 1) == 1);
    }

    // IME edits phrased in UTF-16 against the field (Android's
    // InputConnection, the browser) become byte-range changes. Each change
    // list, applied to the field, gives what the IME asked for.
    {
      namespace sh = glim::shell;
      using glim::toolkit::TextEdit;
      const auto run = [](TextEdit e, const std::vector<sh::TextInputChange>& cs) {
        for (const auto& c : cs)
          e = glim::toolkit::applyText(
            e, std::get<glim::toolkit::TextChange>(glim::toolkit::host::toolkitText(c))
          );
        return e;
      };
      const auto state = [](const TextEdit& e) {
        return sh::TextInputState{
          .active = true, .text = e.text, .selection = {e.selection.start, e.selection.length}
        };
      };
      const TextEdit base{.text = "a你😀b", .selection = {4, 0}};  // caret after 你
      // Compose, then commit, at the caret.
      TextEdit e = run(base, sh::imeCompose(state(base), "ni"));
      assert(e.text == "a你ni😀b" && e.marked && e.marked->start == 4 && e.selection.start == 6);
      e = run(e, sh::imeCommit(state(e), "呢"));
      assert(e.text == "a你呢😀b" && !e.marked && e.selection.start == 7);
      // Delete one unit before (你) and two after (😀); a selection between stays.
      const TextEdit sel{.text = "a你x😀b", .selection = {4, 1}};
      e = run(sel, sh::imeDeleteSurrounding(state(sel), 1, 2));
      assert(e.text == "axb" && e.selection.start == 1 && e.selection.length == 1);
      // After counts from the selection's end.
      const TextEdit abcd{.text = "abcd", .selection = {1, 1}};
      e = run(abcd, sh::imeDeleteSurrounding(state(abcd), 0, 1));
      assert(e.text == "abd" && e.selection.start == 1 && e.selection.length == 1);
      // Past the ends it deletes what there is.
      e = run(base, sh::imeDeleteSurrounding(state(base), 9, 9));
      assert(e.text.empty());
      // Selection and composing regions arrive in UTF-16 units.
      e = run(base, sh::imeSelect(state(base), 1, 4));
      assert(e.selection.start == 1 && e.selection.length == 7);
      assert(sh::imeDeleteSurrounding(state(base), 0, 0).empty());
      // Wayland's text-input-v3 counts in bytes.
      e = run(base, sh::imeDeleteSurroundingBytes(state(base), 3, 4));
      assert(e.text == "ab" && e.selection.start == 1);
      // Its done applies one update: the old preedit goes, text around the
      // cursor is deleted, the commit goes in, then the new preedit.
      const TextEdit ab{.text = "ab", .selection = {1, 0}};
      TextEdit composing = run(ab, sh::imeCompose(state(ab), "xy"));
      sh::TextInputState cs = state(composing);
      cs.marked = sh::TextInputRange{composing.marked->start, composing.marked->length};
      e = run(
        composing,
        sh::imeUpdate(cs, {.deleteBefore = 1, .commit = "Z", .preedit = "qr", .preeditCursor = 1})
      );
      assert(e.text == "Zqrb" && e.marked && e.marked->start == 1 && e.marked->length == 2);
      assert(e.selection.start == 2 && e.selection.length == 0);
      e = run(composing, sh::imeUpdate(cs, {.preedit = "qr"}));
      assert(e.text == "aqrb" && e.selection.start == 3);
      // Every range the shell emits lies inside the text it was computed on.
      const auto inside = [](const std::vector<sh::TextInputChange>& cs, std::size_t size) {
        for (const auto& c : cs)
          if (c.op == sh::TextInputOp::Select && c.selection.start + c.selection.length > size)
            return false;
        return true;
      };
      assert(inside(sh::imeDeleteSurroundingBytes(state(base), 99, 99), base.text.size()));
      assert(inside(sh::imeUpdate(cs, {.deleteBefore = 99, .deleteAfter = 99}), 2));
      // Shells tell the platform only what changed.
      sh::TextInputState moved = cs;
      assert(sh::sameTextInput(cs, moved));
      moved.caret.origin.x += 1;
      assert(!sh::sameTextInput(cs, moved));
      moved = cs;
      moved.marked.reset();
      assert(!sh::sameTextInput(cs, moved));
      moved = cs;
      moved.selection.length = 1;
      assert(!sh::sameTextInput(cs, moved));
      moved = cs;
      moved.multiline = true;
      assert(!sh::sameTextInput(cs, moved));
      moved = cs;
      moved.copyable = "a";
      assert(!sh::sameTextInput(cs, moved));
      // No preedit and nothing to commit: the composition ends.
      e = run(composing, sh::imeUpdate(cs, {}));
      assert(e.text == "ab" && !e.marked && e.selection.start == 1);
    }

    // The clipboard round-trips text where the shell has one, and says
    // Unsupported where it does not; the user's clipboard is restored.
    {
      using glim::shell::ClipboardStatus;
      const glim::shell::ClipboardText before = glim::shell::readClipboard();
      const std::string probe = "glim clipboard \xe2\x9c\x93";
      const ClipboardStatus wrote = glim::shell::writeClipboard(probe);
      const glim::shell::ClipboardText back = glim::shell::readClipboard();
#if defined(__APPLE__) && !TARGET_OS_TV
      assert(wrote == ClipboardStatus::Ok);
      assert(back.status == ClipboardStatus::Ok && back.text == probe);
      if (before.status == ClipboardStatus::Ok) glim::shell::writeClipboard(before.text);
#else
      assert(wrote == ClipboardStatus::Unsupported && back.status == ClipboardStatus::Unsupported);
      assert(before.status == ClipboardStatus::Unsupported);
#endif
    }

    // A secure field gives the shell only its mask, ranges included.
    const glim::toolkit::TextFocus secret{
      .edit = {.text = "pass", .selection = {1, 2}},
      .field = {0, 0, 100, 26},
      .caret = {0, 0, 2, 14},
      .rules = {.secure = true},
    };
    const glim::shell::TextInputState masked = glim::toolkit::host::shellTextInput(secret);
    assert(masked.secure && masked.text == "••••");
    assert(masked.selection.start == 3 && masked.selection.length == 6);
    // Stops cross too, at offsets into the text the shell sees.
    glim::toolkit::TextFocus stopped = secret;
    stopped.stops = {{0, 5}, {2, 13}, {4, 21}};
    const glim::shell::TextInputState placed = glim::toolkit::host::shellTextInput(stopped);
    assert(placed.stops.size() == 3 && placed.stops[1].at == 6 && placed.stops[1].x == 13);
    assert(placed.stops[2].at == 12 && placed.stops[0].x == 5);
    glim::shell::TextInputState shifted = placed;
    shifted.stops[1].x += 1;
    assert(!glim::shell::sameTextInput(placed, shifted));
  }

  // PushTransform: the archive keeps the matrix, and the paint sink turns
  // it into the same perspective group the toolkit hit-tests through.
  // Pre-v9 archives' rotate and tilt kinds decode to the same matrices.
  {
    using glim::toolkit::TransformTag;
    const TransformTag tilted{.scale = {0.8f, 0.8f}, .tilt = {10, 30}, .perspective = 700};
    const glim::Mat4 want = glim::toolkit::transformAt(tilted, {50, 40});
    glim::toolkit::OpsRecorder rec;
    rec.pushTransform(want);
    rec.pop();
    std::vector<std::uint8_t> bytes;
    glim::toolkit::host::encodeOps(rec.ops, bytes);
    std::vector<glim::toolkit::Op> back;
    assert(glim::toolkit::host::decodeOps(bytes.data(), bytes.size(), back) && back == rec.ops);

    glim::paint::Context ctx;
    ctx.setSize({100, 100});
    ctx.beginFrame();
    glim::toolkit::host::ContextSink sink{ctx};
    sink.pushTransform(want);
    sink.pop();
    ctx.finish();
    const glim::Mat4& m = ctx.scene().root.children[0]->params.transform;
    assert(m.is3D());
    for (int i = 0; i < 16; ++i) assert(std::fabs(m.m[i] - want.m[i]) < 1e-5f);

    const auto legacy = [](std::uint16_t ver, std::uint8_t kind, std::vector<float> fields) {
      std::vector<std::uint8_t> v;
      for (const char c : std::string("GLIMUI02")) v.push_back(static_cast<std::uint8_t>(c));
      v.push_back(static_cast<std::uint8_t>(ver));
      v.push_back(0);
      for (const std::uint8_t b : {1, 0, 0, 0, static_cast<int>(kind)}) v.push_back(b);
      for (int i = 0; i < 4; ++i) fields.insert(fields.begin(), 0.f);  // box
      for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i == 4) v.insert(v.end(), {0, 0});  // empty mark
        std::uint32_t u = 0;
        std::memcpy(&u, &fields[i], sizeof(u));
        for (int k = 0; k < 4; ++k) v.push_back(static_cast<std::uint8_t>((u >> (8 * k)) & 0xff));
      }
      std::vector<glim::toolkit::Op> ops;
      assert(glim::toolkit::host::decodeOps(v.data(), v.size(), ops) && ops.size() == 1);
      assert(ops[0].kind == glim::toolkit::Op::Kind::PushTransform);
      return ops[0].matrix;
    };
    const auto same = [](const glim::Mat4& a, const glim::Mat4& b) {
      for (int i = 0; i < 16; ++i)
        if (std::fabs(a.m[i] - b.m[i]) > 1e-5f) return false;
      return true;
    };
    assert(same(legacy(8, 22, {10, 30, 700, 0.8f, 50, 40}), want));
    assert(same(legacy(8, 13, {30, 5, 6}), glim::toolkit::transformAt({.rotate = 30}, {5, 6})));
    assert(same(legacy(8, 10, {3, -4}), glim::Mat4::translate(3, -4)));
  }

  // PushBlur: the archive keeps sigma, and the paint sink blurs the group's
  // content with it, the value paint snaps.
  {
    glim::toolkit::OpsRecorder rec;
    rec.pushBlur(16.f);
    rec.pop();
    std::vector<std::uint8_t> bytes;
    glim::toolkit::host::encodeOps(rec.ops, bytes);
    std::vector<glim::toolkit::Op> back;
    assert(glim::toolkit::host::decodeOps(bytes.data(), bytes.size(), back) && back == rec.ops);
    assert(back[0].blur == 16.f);

    glim::paint::Context ctx;
    ctx.setSize({100, 100});
    ctx.beginFrame();
    glim::toolkit::host::ContextSink sink{ctx};
    sink.pushBlur(16.f);
    sink.fill({10, 10, 20, 20}, 0xffffffffu);
    sink.pop();
    ctx.finish();
    const glim::paint::GroupParams& p = ctx.scene().root.children[0]->params;
    assert(p.contentBlur == 16.f && p.backdropBlur == 0.f && !p.lens && !p.shadow);
  }

  // PushBackdrop: the archive keeps the box, radius and sigma, and the
  // paint sink makes a leaf frost plate: bounds, rounded by clipRadius,
  // with no shapes, so paint frosts the bounds.
  {
    glim::toolkit::OpsRecorder rec;
    rec.pushBackdrop({10, 20, 30, 40}, 6, 8.f);
    rec.pop();
    std::vector<std::uint8_t> bytes;
    glim::toolkit::host::encodeOps(rec.ops, bytes);
    std::vector<glim::toolkit::Op> back;
    assert(glim::toolkit::host::decodeOps(bytes.data(), bytes.size(), back) && back == rec.ops);
    assert(back[0].blur == 8.f && back[0].radius == 6 && back[0].box.h == 40);

    glim::paint::Context ctx;
    ctx.setSize({100, 100});
    ctx.beginFrame();
    glim::toolkit::host::ContextSink sink{ctx};
    sink.pushBackdrop({10, 20, 30, 40}, 6, 8.f);
    sink.pop();
    ctx.finish();
    const glim::paint::Group& g = *ctx.scene().root.children[0];
    assert(g.params.backdropBlur == 8.f && g.params.contentBlur == 0.f && !g.params.lens);
    assert(g.params.bounds.origin.x == 10 && g.params.bounds.size.y == 40);
    assert(g.params.clipRadius.lt == 6.f && g.shapes.empty() && g.children.empty());
  }

  // Every Op member is bound by name, so a new one fails to build until it
  // is listed here, and each must reach operator==, or an op that changes
  // only that member would compare equal to the old one.
  {
    using glim::toolkit::Op;
    const auto members = [](const Op& o) {
      [[maybe_unused]] const auto& [kind, entry, box, radius, plus, foreign, edge, tint, material, glassMerge, rgba, rgba2, image, slot, width, size, condense, textWeight, matrix, cut, thickness, startDeg, sweepDeg, dotPitch, sigma, sox, soy, expand, shadowColor, casterOpacity, opacity, fade, blur, pts, text, mark] =
        o;
      return 36;
    };
    const std::vector<void (*)(Op&)> changes = {
      [](Op& o) { o.kind = Op::Kind::Fill; },
      [](Op& o) { o.entry.text = "e"; },
      [](Op& o) { o.box.w = 1; },
      [](Op& o) { o.radius = 1; },
      [](Op& o) { o.plus = true; },
      [](Op& o) { o.foreign = true; },
      [](Op& o) { o.edge = 1; },
      [](Op& o) { o.tint = 1; },
      [](Op& o) { o.material = 1; },
      [](Op& o) { o.glassMerge = false; },
      [](Op& o) { o.rgba = 1; },
      [](Op& o) { o.rgba2 = 1; },
      [](Op& o) { o.image = 1; },
      [](Op& o) { o.slot = 1; },
      [](Op& o) { o.width = 1; },
      [](Op& o) { o.size = 1; },
      [](Op& o) { o.condense = 2; },
      [](Op& o) { o.textWeight = 1; },
      [](Op& o) { o.matrix = glim::Mat4::translate(1, 0); },
      [](Op& o) { o.cut = 1; },
      [](Op& o) { o.thickness = 1; },
      [](Op& o) { o.startDeg = 1; },
      [](Op& o) { o.sweepDeg = 1; },
      [](Op& o) { o.dotPitch = 1; },
      [](Op& o) { o.sigma = 1; },
      [](Op& o) { o.sox = 1; },
      [](Op& o) { o.soy = 1; },
      [](Op& o) { o.expand = 1; },
      [](Op& o) { o.shadowColor = 1; },
      [](Op& o) { o.casterOpacity = 0; },
      [](Op& o) { o.opacity = 0; },
      [](Op& o) { o.fade.toAlpha = 0.5f; },
      [](Op& o) { o.blur = 1; },
      [](Op& o) { o.pts = {1}; },
      [](Op& o) { o.text = "t"; },
      [](Op& o) { o.mark = "m"; },
    };
    assert(changes.size() == static_cast<std::size_t>(members(Op{})));
    for (const auto change : changes) {
      Op changed;
      change(changed);
      assert(changed != Op{});
    }
  }

  assert(mapKey(Key::DpadLeft) == glim::toolkit::Key::Left);
  assert(mapKey(Key::DpadRight) == glim::toolkit::Key::Right);
  assert(mapKey(Key::DpadUp) == glim::toolkit::Key::Up);
  assert(mapKey(Key::DpadDown) == glim::toolkit::Key::Down);
  assert(mapKey(Key::Enter) == glim::toolkit::Key::Activate);
  assert(mapKey(Key::DpadCenter) == glim::toolkit::Key::Activate);
  assert(mapKey(Key::Escape) == glim::toolkit::Key::Cancel);
  assert(!mapKey(Key::Unknown));

  // A11y bridge mapping: roles, id fallback for labels, range values, flags, parents.
  {
    using glim::toolkit::A11yNode;
    using glim::toolkit::A11yRange;
    using glim::toolkit::A11yRole;
    using glim::toolkit::A11yState;
    std::vector<A11yNode> nodes{
      {.id = "plate", .kind = "Layer", .box = {10, 20, 30, 40}},
      {.kind = "Clip", .label = "Sun", .box = {12, 22, 4, 4}, .parent = 0},
      {.id = "dim",
       .kind = "Slider",
       .traits = {.role = A11yRole::Slider, .range = A11yRange{3, 0, 10}}},
      {.label = "Wi-Fi",
       .traits = {.role = A11yRole::Switch, .states = {A11yState::Checked, A11yState::Disabled}}},
    };
    const std::vector<glim::shell::A11yElement> el = glim::toolkit::host::shellA11y(nodes);
    using Out = glim::shell::A11yRole;
    assert(el.size() == 4);
    assert(el[0].role == Out::Group && el[0].label == "plate" && el[0].parent == -1);
    assert(el[0].frame.origin.x == 10 && el[0].frame.size.y == 40);
    assert(el[1].role == Out::Text && el[1].label == "Sun" && el[1].parent == 0);
    assert(el[2].role == Out::Slider && el[2].value == "3");
    assert(el[3].role == Out::Switch && el[3].checked && el[3].disabled);
    assert(el[3] == el[3] && !(el[2] == el[3]));
    assert(!el[2].adjustable);
    nodes[2].traits.actions = {glim::toolkit::A11yAction::Increment};
    assert(glim::toolkit::host::shellA11y(nodes)[2].adjustable);
    nodes[2].focusIndex = 4;
    assert(!glim::toolkit::host::shellA11y(nodes)[2].focused);
    assert(glim::toolkit::host::shellA11y(nodes, 4)[2].focused);
    assert(glim::shell::focusedIndex(glim::toolkit::host::shellA11y(nodes, 4)) == 2);
    nodes[0].id.clear();
    assert(glim::toolkit::host::shellA11y(nodes)[0].label.empty());
    assert(!el[0].selection && !el[0].secure);
    nodes[0].traits = {
      .role = A11yRole::TextField,
      .value = "••",
      .selection = glim::toolkit::TextRange{3, 3},
      .states = {A11yState::Secure},
    };
    const glim::shell::A11yElement field = glim::toolkit::host::shellA11y(nodes)[0];
    assert(field.role == Out::TextField && field.secure);
    assert(field.selection && field.selection->start == 3 && field.selection->length == 3);
    glim::shell::A11yElement moved = field;
    moved.selection = glim::shell::TextInputRange{3, 0};
    glim::shell::A11yElement shown = field;
    shown.secure = false;
    assert(field == field && !(moved == field) && !(shown == field));
  }

  // performA11y: each OS command becomes the toolkit input it stands for.
  {
    using namespace glim::toolkit;
    using glim::shell::A11yCommand;
    using glim::toolkit::host::performA11y;
    int taps = 0;
    int value = 0;
    const auto tree = [&] {
      return column(toBlock(Knob{&taps, &value}), toBlock(Knob{&taps, &value}));
    };
    const auto build = [&] {
      Block t = tree();
      const Box b = place(t, {0, 320, 0, 200});
      return std::pair<Block, Box>(std::move(t), b);
    };
    const auto [t, b] = build();
    const std::vector<A11yNode> nodes = a11yNodes(t, b);
    const A11yNode& second = nodes[1];
    Screen screen;
    assert(performA11y(screen, second, A11yCommand::Activate, build) && taps == 1);
    assert(performA11y(screen, second, A11yCommand::Increment, build));
    assert(performA11y(screen, second, A11yCommand::Decrement, build));
    assert(performA11y(screen, second, A11yCommand::Increment, build) && value == 1);
    screen.focus = 0;
    assert(performA11y(screen, second, A11yCommand::Focus, build));
    assert(screen.focus == 1 && screen.focusVisible);
    assert(!performA11y(screen, second, A11yCommand::Focus, build));
    A11yNode label = second;
    label.focusIndex = -1;
    assert(!performA11y(screen, label, A11yCommand::Focus, build) && screen.focus == 1);
  }

  // A screen reader's step reaches the node it names, even when another
  // node covers the centre of its frame.
  {
    using namespace glim::toolkit;
    using glim::shell::A11yCommand;
    using glim::toolkit::host::performA11y;
    Store store;
    Engine e;
    e.store = store;
    State<float> v = rootScope(e).state("level", 5.0f);
    int taps = 0;
    const auto build = [&] {
      Block t = stack(
        slider({.value = v, .lo = 0, .hi = 10, .step = 1, .width = 200}),
        column(translate(80, 0), tap(lines("Cover"), [&] { ++taps; }))
      );
      const Box b = e.place(t, {0, 320, 0, 200});
      return std::pair<Block, Box>(std::move(t), b);
    };
    const auto [t, b] = build();
    std::optional<A11yNode> knob;
    for (const A11yNode& n : a11yNodes(t, b, e))
      if (n.kind == "Slider") knob = n;
    assert(knob && knob->focusIndex >= 0);
    Screen screen;
    assert(performA11y(screen, *knob, A11yCommand::Increment, build, e));
    assert(*v == 6.0f);
    assert(performA11y(screen, *knob, A11yCommand::Decrement, build, e));
    assert(*v == 5.0f && taps == 0);
  }

  // Present seam: the Engine's Presenter answers; without one, Unsupported.
  {
    using namespace glim::shell;
    using glim::toolkit::host::Presenter;
    std::string asked;
    const Presenter fake{[&asked](const PresentRequest& r, PresentDone done) {
      asked = r.text;
      done({PresentStatus::Done, "copy"});
    }};
    const glim::toolkit::Env env{&fake, &typeid(Presenter), std::nullopt};
    glim::toolkit::Engine e;
    e.env = env;
    PresentResult got;
    glim::toolkit::host::present(e, {.text = "hi"}, [&got](const PresentResult& r) { got = r; });
    assert(asked == "hi" && got.status == PresentStatus::Done && got.detail == "copy");
    glim::toolkit::host::present(glim::toolkit::Engine{}, {}, [&got](const PresentResult& r) {
      got = r;
    });
    assert(got.status == PresentStatus::Unsupported);
  }

  // Paint counters land on the trace timeline.
  {
    const std::string path = "glim-host-trace.json";
    assert(glim::trace::startFile(path.c_str()));
    glim::paint::Stats s{};
    s.textureBytes = 4096;
    glim::toolkit::host::traceStats(s);
    glim::trace::stopFile();
    std::ifstream in(path);
    const std::string json{std::istreambuf_iterator<char>(in), {}};
    std::filesystem::remove(path);
    assert(json.find("\"name\":\"texture_bytes\",\"ph\":\"C\"") != std::string::npos);
    assert(json.find("\"value\":4096") != std::string::npos);
  }

  // Embedded diff: attach new, place on move only, detach removed.
  {
    using glim::paint::SlotPlacement;
    LogEmbedder e;
    glim::toolkit::host::EmbedFrames attached;
    const glim::Rect r1{{0, 0}, {10, 10}}, r2{{5, 0}, {10, 10}};
    glim::toolkit::host::syncEmbeds(
      e,
      {SlotPlacement{.id = 1, .windowLogical = r1}, SlotPlacement{.id = 2, .windowLogical = r1}},
      attached
    );
    glim::toolkit::host::syncEmbeds(
      e,
      {SlotPlacement{.id = 1, .windowLogical = r1}, SlotPlacement{.id = 2, .windowLogical = r2}},
      attached
    );
    glim::toolkit::host::syncEmbeds(e, {SlotPlacement{.id = 2, .windowLogical = r2}}, attached);
    assert(e.log == "a1a2p2d1");
    assert(attached.size() == 1 && attached.at(2).origin.x == 5);
  }

  // Primitive ops: elements serialize without new codec edits.
  {
    using glim::toolkit::Box;
    using glim::toolkit::Op;
    using glim::toolkit::OpsRecorder;
    OpsRecorder rec;
    rec.fill({0, 0, 10, 10}, 0xff0000ff, "m1");
    rec.fillRounded({0, 0, 10, 10}, 3, 0x00ff00ff);
    rec.fillGradient({0, 0, 10, 10}, 7, 0x111111ff, 0x222222ff, "m2");
    rec.stroke({0, 0, 10, 10}, 4, 2.0f, 0xffffffff);
    rec.text(1.0f, 2.0f, "hi", 0xffffffff, 14.0f, "m3");
    rec.image({0, 0, 10, 10}, 9, true);
    rec.pushGlass(
      {0, 0, 10, 10},
      12,
      static_cast<std::uint8_t>(glim::toolkit::GlassEdge::Full),
      0,
      static_cast<std::uint8_t>(glim::toolkit::GlassMaterial::Clear)
    );
    rec.pushClip({0, 0, 10, 10});
    rec.pop();
    rec.slot({0, 0, 10, 10}, 7);
    std::vector<std::uint8_t> bytes;
    glim::toolkit::host::encodeOps(rec.ops, bytes);
    std::vector<Op> back;
    assert(glim::toolkit::host::decodeOps(bytes.data(), bytes.size(), back));
    assert(back == rec.ops);
    assert(!glim::toolkit::host::decodeOps(bytes.data(), bytes.size() - 1, back));
    bytes[3] ^= 0xff;
    assert(!glim::toolkit::host::decodeOps(bytes.data(), bytes.size(), back));
  }

  // Every newer op kind survives the archive round trip field for field.
  {
    using glim::toolkit::Op;
    using glim::toolkit::OpsRecorder;
    OpsRecorder rec;
    const float pts[6] = {0, 0, 5, 5, 10, 0};
    rec.pushTransform(glim::toolkit::transformAt({.rotate = 30.0f, .skew = {10, 0}}, {5, 6}));
    rec.fillRadial({0, 0, 10, 10}, 2, 0xff0000ff, 0xff000000, "r");
    rec.fillChamfer({0, 0, 10, 10}, 3.0f, 0x00ff00ff);
    rec.strokeChamfer({0, 0, 10, 10}, 3.0f, 1.5f, 0x0000ffff, "c");
    rec.arc(5, 5, 4, 1, -90, 180, 0xffffffff);
    rec.polyline(pts, 3, 2.0f, 6.0f, 0x123456ff, "p");
    rec.pushShadow(12.0f, 1.0f, 4.0f, 0x000000a6, 2.0f, 0.25f);
    rec.pushBlend(glim::toolkit::BlendMode::Plus);
    rec.pushOpacity(0.4f);
    rec.pushFade({{1, 2}, {3, 4}, 0.5f, 0.25f});
    for (int i = 0; i < 5; ++i) rec.pop();
    std::vector<std::uint8_t> bytes;
    glim::toolkit::host::encodeOps(rec.ops, bytes);
    std::vector<Op> back;
    assert(glim::toolkit::host::decodeOps(bytes.data(), bytes.size(), back));
    assert(back == rec.ops);
  }

  // Lens material survives the op archive round trip.
  {
    using glim::toolkit::Box;
    using glim::toolkit::Op;
    using glim::toolkit::OpsRecorder;
    OpsRecorder rec;
    rec.pushGlass({0, 0, 10, 10}, 12, 15, 0xd8a84eff, 1);
    rec.pushGlass({0, 0, 10, 10}, 8, 15, 0, 2);
    std::vector<std::uint8_t> bytes;
    glim::toolkit::host::encodeOps(rec.ops, bytes);
    std::vector<Op> back;
    assert(glim::toolkit::host::decodeOps(bytes.data(), bytes.size(), back));
    assert(back == rec.ops);
    assert(back[0].material == 1 && back[0].tint == 0xd8a84eff);
    assert(back[1].material == 2);
  }

  // Archives up to v9 may hold a glow scope (kind 20): it decodes to a Plus
  // group whose first draw is the light, as glow() records it now.
  {
    using glim::toolkit::Op;
    std::vector<std::uint8_t> v9;
    auto put = [&](std::uint32_t u, int n) {
      for (int i = 0; i < n; ++i) v9.push_back(static_cast<std::uint8_t>((u >> (8 * i)) & 0xff));
    };
    auto putF32 = [&](float f) {
      std::uint32_t u = 0;
      std::memcpy(&u, &f, sizeof(u));
      put(u, 4);
    };
    for (const char* m = "GLIMUI02"; *m; ++m) put(static_cast<std::uint8_t>(*m), 1);
    put(9, 2);
    put(2, 4);  // two ops
    put(20, 1);
    for (const float f : {1.f, 2.f, 30.f, 10.f}) putF32(f);
    put(1, 2);
    put('g', 1);  // mark "g"
    put(5, 4);    // radius
    put(0, 4);    // glow
    put(0xff6a00ffu, 4);
    putF32(0.3f);
    put(static_cast<std::uint8_t>(Op::Kind::Pop), 1);
    std::vector<Op> back;
    assert(glim::toolkit::host::decodeOps(v9.data(), v9.size(), back));
    glim::toolkit::OpsRecorder now;
    glim::toolkit::glow(now, {1, 2, 30, 10}, 5, 0xff6a00ffu, 0.3f);
    now.ops[1].mark = "g";
    assert(back == now.ops);
  }

  // Pre-v4 archives carry no material byte, and pre-v10 a clear flag: a
  // clear plate decodes as the Clear material.
  {
    using glim::toolkit::Op;
    std::vector<std::uint8_t> v3;
    const char* magic = "GLIMUI02";
    for (int i = 0; i < 8; ++i) v3.push_back(static_cast<std::uint8_t>(magic[i]));
    v3.push_back(3);
    v3.push_back(0);  // u16 version 3, little-endian
    v3.push_back(1);
    v3.push_back(0);
    v3.push_back(0);
    v3.push_back(0);  // u32 op count 1
    v3.push_back(static_cast<std::uint8_t>(Op::Kind::PushGlass));
    auto putF32 = [&](float f) {
      std::uint32_t u = 0;
      std::memcpy(&u, &f, sizeof(u));
      for (int i = 0; i < 4; ++i) v3.push_back(static_cast<std::uint8_t>((u >> (8 * i)) & 0xff));
    };
    putF32(0.f);
    putF32(0.f);
    putF32(10.f);
    putF32(10.f);  // box
    v3.push_back(0);
    v3.push_back(0);  // empty mark
    v3.push_back(12);
    v3.push_back(0);
    v3.push_back(0);
    v3.push_back(0);   // i32 radius 12
    v3.push_back(1);   // clear
    v3.push_back(15);  // edge
    v3.push_back(0);
    v3.push_back(0);
    v3.push_back(0);
    v3.push_back(0);  // u32 tint 0
    std::vector<Op> back;
    assert(glim::toolkit::host::decodeOps(v3.data(), v3.size(), back));
    assert(back.size() == 1);
    assert(back[0].kind == Op::Kind::PushGlass);
    // Its clear flag becomes the Clear material.
    assert(back[0].material == static_cast<std::uint8_t>(glim::toolkit::GlassMaterial::Clear));
    assert(back[0].edge == 15 && back[0].radius == 12);
  }

  // Effects mix: tags on a composed node and effects a custom element
  // paints itself nest in one op stream, survive the archive, and render.
  {
    using namespace glim::toolkit;
    host::LayerFeed feed;
    Block t = fxScene();
    const Box tb = place(t, {0, 200, 0, 200});
    OpsRecorder rec;
    paintTree(t, tb, Engine{}, rec, feed);
    std::vector<Op::Kind> pushes;
    std::vector<float> casters;
    int depth = 0, maxDepth = 0;
    for (const Op& o : rec.ops) {
      if (o.kind == Op::Kind::PushShadow || o.kind == Op::Kind::PushBlend) {
        pushes.push_back(o.kind);
        maxDepth = std::max(maxDepth, ++depth);
        if (o.kind == Op::Kind::PushShadow) casters.push_back(o.casterOpacity);
      }
      if (o.kind == Op::Kind::Pop) --depth;
    }
    // The tag's shadow, then the card's own shadow and glow inside it.
    assert(
      (pushes ==
       std::vector<Op::Kind>{Op::Kind::PushShadow, Op::Kind::PushShadow, Op::Kind::PushBlend})
    );
    assert((casters == std::vector<float>{0.5f, 0.f}));
    assert(maxDepth == 2 && depth == 0);
    std::vector<std::uint8_t> bytes;
    host::encodeOps(rec.ops, bytes);
    std::vector<Op> back;
    assert(host::decodeOps(bytes.data(), bytes.size(), back) && back == rec.ops);

    // Same tree through the paint pipeline (CPU raster).
    glim::paint::Context ctx;
    ctx.setSize({200, 200});
    ctx.beginFrame();
    ctx.setFillColor(0x404040ffu);
    ctx.fill(glim::Rect::fromSize({200, 200}));
    host::ContextSink sink{ctx};
    paintTree(t, tb, Engine{}, sink, feed);
    ctx.finish();
    std::vector<std::uint8_t> px(200 * 200 * 4);
    glim::paint::rasterScene(ctx.scene(), 200, 200, px.data());
    auto at = [&](int x, int y) { return &px[static_cast<std::size_t>((y * 200 + x) * 4)]; };
    // Card at (40,40,60,40) on gray: the hidden caster paints no red, the
    // glow adds green, and the card's own shadow darkens below-right.
    const std::uint8_t bg = at(5, 5)[0];
    const std::uint8_t* c = at(70, 60);
    assert(c[0] < bg && c[1] > 150);
    const std::uint8_t* s = at(104, 84);
    assert(s[0] < bg && s[1] < bg && s[2] < bg);
  }

  // The host's edit menu: actions fixed at open from the clipboard, a pick
  // runs through the injected clipboard, and the menu overlays the tree.
  {
    using namespace glim::toolkit;
    static std::string board;
    static bool full;
    const host::ClipboardAccess clip{
      [](glim::shell::ClipboardSource) {
        return glim::shell::ClipboardText{
          full ? glim::shell::ClipboardStatus::Ok : glim::shell::ClipboardStatus::Empty, board
        };
      },
      [](std::string_view s) {
        board = std::string(s);
        full = true;
        return glim::shell::ClipboardStatus::Ok;
      },
    };
    Store store;
    Engine e;
    e.store = store;
    State<TextEdit> value =
      rootScope(e).state("menu", TextEdit{.text = "hello", .selection = {0, 5}});
    const auto build = [&] { return textField({.value = value, .width = 200}); };
    Block t = build();
    const Box tb = e.place(t, {0, 300, 0, 100});
    Screen s;
    s.focus = 0;
    full = false;
    using A = TextAction;
    assert((host::editMenuActions(s, t, tb, e, clip) == std::vector<A>{A::Cut, A::Copy}));
    assert(host::runEditAction(s, t, tb, A::Cut, e, clip));
    assert(board == "hello" && value->text.empty());
    t = build();
    assert((host::editMenuActions(s, t, tb, e, clip) == std::vector<A>{A::Paste}));
    assert(host::runEditAction(s, t, tb, A::Paste, e, clip) && value->text == "hello");
    // Copy changes nothing in the field, so it reports no change.
    t = build();
    value = TextEdit{.text = "hi", .selection = {0, 2}};
    assert(!host::runEditAction(s, t, tb, A::Copy, e, clip) && board == "hi");
    // A clipboard that refuses the write keeps the cut text in the field.
    const host::ClipboardAccess refuses{clip.read, [](std::string_view) {
                                          return glim::shell::ClipboardStatus::Unsupported;
                                        }};
    t = build();
    assert(!host::runEditAction(s, t, tb, A::Cut, e, refuses) && value->text == "hi");
    // Overlay: only while open, with one button per action.
    std::optional<A> picked;
    const auto pick = [&](A a) { picked = a; };
    const auto taps = [](const Block& b, const Box& bx, const Engine& en) {
      int n = 0;
      for (const auto& node : a11yNodes(b, bx, en)) n += node.traits.role == A11yRole::Button;
      return n;
    };
    Block closed = host::withEditMenu(build(), s, {A::Copy}, pick);
    assert(taps(closed, e.place(closed, {0, 300, 0, 100}), e) == 0);
    s.menuAt = glim::Vec2{10, 10};
    Block open = host::withEditMenu(build(), s, {A::Copy, A::Paste}, pick);
    assert(taps(open, e.place(open, {0, 300, 0, 100}), e) == 2);

    // An app's own edit menu reaches the field last focused, though the
    // press that picks moved focus to the menu: the pick runs once the
    // press is done, with focus back on that field.
    s.menuAt.reset();
    value = TextEdit{.text = "hi", .selection = {0, 2}};
    full = false;
    host::EditRouter router(clip);
    const host::EditCommands commands = router.commands();
    assert(commands.available().empty());
    const auto two = [&] {
      Block tree = row(textField({.value = value, .width = 100}), tap(lines("menu"), [] {}));
      Box box = e.place(tree, {0, 300, 0, 100});
      return std::pair<Block, Box>(std::move(tree), box);
    };
    {
      auto [tree, box] = two();
      s.focus = 0;
      router.noteFocus(s, tree, box, e);
    }
    assert((commands.available() == std::vector<A>{A::Cut, A::Copy}));
    s.focus = 1;
    commands.pick(A::Cut);
    assert(router.runPending(s, two, e) && value->text.empty() && board == "hi");
    assert(s.focus == 0 && !router.runPending(s, two, e));
    {
      auto [tree, box] = two();
      router.noteFocus(s, tree, box, e);
    }
    assert((commands.available() == std::vector<A>{A::Undo, A::Paste}));
    // Focus elsewhere than a field keeps the field it last held.
    {
      auto [tree, box] = two();
      s.focus = 1;
      router.noteFocus(s, tree, box, e);
    }
    commands.pick(A::Undo);
    assert(router.runPending(s, two, e) && value->text == "hi");
    // The context menu routes its pick the same way.
    router.pick(A::SelectAll, 0);
    value = TextEdit{.text = "hi"};
    assert(router.runPending(s, two, e) && value->selection.length == 2);
    // A field gone from the tree offers nothing, as a pick on it does
    // nothing.
    {
      Block tree = tap(lines("menu"), [] {});
      const Box box = e.place(tree, {0, 300, 0, 100});
      s.focus = -1;
      router.noteFocus(s, tree, box, e);
    }
    assert(commands.available().empty());
  }

  // paintScreen draws the focused field's caret only in its on phase.
  {
    using namespace glim::toolkit;
    Store store;
    Engine e;
    e.store = store;
    State<TextEdit> value = rootScope(e).state("caret", TextEdit{.text = "ab"});
    Block t = textField({.value = value, .width = 100});
    const Box tb = e.place(t, {0, 120, 0, 40});
    const auto lit = [&](bool on) {
      host::LayerFeed feed;
      glim::paint::Context ctx;
      ctx.setSize({120, 40});
      ctx.beginFrame();
      host::paintScreen(ctx, t, tb, e, feed, 0, false, on);
      ctx.finish();
      std::vector<std::uint8_t> px(120 * 40 * 4);
      glim::paint::rasterScene(ctx.scene(), 120, 40, px.data());
      return px;
    };
    assert(lit(true) != lit(false));
  }

  // The OS's display settings become the Store's prefs, one for one.
  {
    using glim::toolkit::A11yPref;
    using glim::toolkit::host::a11yPrefs;
    assert(a11yPrefs({}).empty());
    assert((a11yPrefs({.reduceMotion = true}) == glim::toolkit::A11yPrefs{A11yPref::ReduceMotion}));
    assert((a11yPrefs({.highContrast = true}) == glim::toolkit::A11yPrefs{A11yPref::HighContrast}));
    assert(
      (a11yPrefs({.reduceTransparency = true}) ==
       glim::toolkit::A11yPrefs{A11yPref::ReduceTransparency})
    );
    assert(
      (a11yPrefs({.reduceMotion = true, .highContrast = true, .reduceTransparency = true}) ==
       glim::toolkit::A11yPrefs{
         A11yPref::ReduceMotion, A11yPref::HighContrast, A11yPref::ReduceTransparency
       })
    );
  }

  // The layer feed uploads once per image store, and again for a new one:
  // its id never names another context's image.
  {
    namespace host = glim::toolkit::host;
    host::LayerFeed feed;
    const std::uint8_t one[4] = {};
    const auto pass = [&](glim::paint::Context& ctx) {
      ctx.setSize({64, 64});
      ctx.beginFrame();
      host::paintScreen(ctx, glim::toolkit::Block{}, {0, 0, 64, 64}, host::measureEngine(), feed);
      ctx.finish();
    };
    {
      glim::paint::Context ctx;
      for (int i = 0; i < 3; ++i) pass(ctx);
      // Three passes, one upload: the next image takes the second id.
      assert(feed.id == 1 && ctx.addImage(1, 1, one) == 2);
    }
    for (int i = 0; i < 2; ++i) {
      glim::paint::Context ctx;
      ctx.addImage(1, 1, one);
      pass(ctx);
      const auto board = ctx.images().get(feed.id);
      assert(board && board->get().width == 64);
    }
  }

  // pushGlass material maps to the matching paint lens preset.
  {
    using glim::toolkit::GlassMaterial;
    using glim::toolkit::host::ContextSink;
    auto painted = [](std::uint8_t material, std::uint32_t tint) {
      glim::paint::Context ctx;
      ctx.setSize({100, 100});
      ctx.beginFrame();
      ContextSink sink{ctx};
      sink.pushGlass({0, 0, 50, 50}, 12, 15, tint, material);
      sink.pop();
      ctx.finish();
      const glim::paint::Scene& scene = ctx.scene();
      assert(!scene.root.children.empty());
      const auto& params = scene.root.children[0]->params;
      assert(params.lens.has_value());
      return *params.lens;
    };
    const glim::paint::Lens def = painted(0, 0);
    assert(def.material == glim::paint::LensMaterial::Glass);
    assert(def.mergeKPx > 0.f);
    const glim::paint::Lens clear = painted(static_cast<std::uint8_t>(GlassMaterial::Clear), 0);
    assert(clear.material == glim::paint::LensMaterial::Glass);
    assert(clear.variant == glim::paint::LensVariant::Clear && def.variant != clear.variant);
    // merge = false keeps a plate's own outline next to its neighbors.
    {
      glim::paint::Context ctx;
      ctx.setSize({100, 100});
      ctx.beginFrame();
      ContextSink sink{ctx};
      sink.pushGlass({0, 0, 50, 50}, 12, 15, 0, 0, false);
      sink.pop();
      ctx.finish();
      const auto& lens = ctx.scene().root.children[0]->params.lens;
      assert(lens && lens->mergeKPx == 0.f && lens->thicknessPx > 0.f);
    }
    // The tag reaches the sink and survives the op archive.
    {
      glim::toolkit::OpsRecorder rec;
      rec.pushGlass({0, 0, 5, 5}, 4, 15, 0, 0, false);
      std::vector<std::uint8_t> bytes;
      glim::toolkit::host::encodeOps(rec.ops, bytes);
      std::vector<glim::toolkit::Op> back;
      assert(glim::toolkit::host::decodeOps(bytes.data(), bytes.size(), back) && back.size() == 1);
      assert(!back[0].glassMerge);
    }
    const glim::paint::Lens metal =
      painted(static_cast<std::uint8_t>(GlassMaterial::LiquidMetal), 0xd8a84eff);
    assert(metal.material == glim::paint::LensMaterial::LiquidMetal);
    assert(metal.transmit == 0.f && metal.tint.rgba == 0xd8a84eff);
    const glim::paint::Lens water = painted(static_cast<std::uint8_t>(GlassMaterial::Water), 0);
    assert(water.material == glim::paint::LensMaterial::Water);
    assert(water.transmit == 1.f);
    const glim::paint::Lens teal =
      painted(static_cast<std::uint8_t>(GlassMaterial::Water), 0x2a9d8fff);
    assert(teal.tint.rgba == 0x2a9d8fff);
  }

  // glass({.material}) through the bridge is paint's preset for that
  // material; only a tint the app set replaces the preset's.
  {
    using glim::paint::Lens;
    using glim::toolkit::GlassMaterial;
    using glim::toolkit::GlassTag;
    auto bridged = [](GlassTag t) {
      glim::paint::Context ctx;
      ctx.setSize({100, 100});
      ctx.beginFrame();
      glim::toolkit::host::ContextSink sink{ctx};
      sink.pushGlass(
        {0, 0, 50, 50},
        t.radius,
        static_cast<std::uint8_t>(t.edge),
        t.tint,
        static_cast<std::uint8_t>(t.material),
        t.merge
      );
      sink.pop();
      ctx.finish();
      return *ctx.scene().root.children[0]->params.lens;
    };
    auto preset = [](const Lens& a, const Lens& b) {
      return a.variant == b.variant && a.material == b.material && a.tint.rgba == b.tint.rgba &&
             a.ior == b.ior && a.thicknessPx == b.thicknessPx && a.mergeKPx == b.mergeKPx &&
             a.refDistance == b.refDistance && a.dispersion == b.dispersion &&
             a.transmit == b.transmit && a.rippleAmp == b.rippleAmp && a.envSoft == b.envSoft &&
             a.absorbK == b.absorbK && a.swellAmp == b.swellAmp &&
             a.swellScale.x == b.swellScale.x && a.swellScale.y == b.swellScale.y &&
             a.motion.period == b.motion.period && a.motion.travel == b.motion.travel &&
             a.motion.moveShare == b.motion.moveShare && a.motion.curve == b.motion.curve &&
             a.motion.bounce == b.motion.bounce && a.envLight == b.envLight;
    };
    assert(preset(bridged(glim::toolkit::glass({.material = GlassMaterial::Water})), Lens::water())
    );
    assert(preset(
      bridged(glim::toolkit::glass({.material = GlassMaterial::LiquidMetal})), Lens::liquidMetal()
    ));
    assert(preset(bridged(glim::toolkit::glass({.material = GlassMaterial::Clear})), Lens::clear())
    );
    Lens deep = Lens::water();
    deep.tint = glim::Color{0x1d3557ff};
    assert(preset(
      bridged(glim::toolkit::glass({.tint = 0x1d3557ff, .material = GlassMaterial::Water})), deep
    ));
    assert(preset(
      bridged(glim::toolkit::glass({.tint = 0xd8a84eff, .material = GlassMaterial::LiquidMetal})),
      Lens::liquidMetal(glim::Color{0xd8a84eff})
    ));
    // The toolkit's own glass keeps its token thickness.
    Lens plain;
    plain.thicknessPx = glim::toolkit::Tokens::kGlassThickness;
    assert(preset(bridged(glim::toolkit::glass()), plain));
  }

  // Theme defaults mirror the fallback; a themed scope overrides them.
  {
    using glim::toolkit::Engine;
    using glim::toolkit::themeColor;
    using glim::toolkit::themed;
    constexpr static glim::toolkit::ThemeKey kTestCard{glim::toolkit::themeKey("test.card")};
    constexpr std::uint32_t kTestCardDefault = 0x2c2c2eff;
    glim::toolkit::Env env{nullptr, nullptr, std::nullopt};
    Engine plain{env, glim::toolkit::StoreRef{}};
    assert(themeColor(plain, kTestCard, kTestCardDefault) == kTestCardDefault);
    struct Probe {
      const char* kind() const { return "Probe"; }
      std::uint32_t& out;
      glim::toolkit::Box place(glim::toolkit::Constraints c, const Engine& e) const {
        out = themeColor(e, kTestCard, kTestCardDefault);
        return glim::toolkit::resolveSize(10, 10, c);
      }
    };
    std::uint32_t seen = 0;
    auto tree = themed(
      themeColor(kTestCard, 0x123456ff), glim::toolkit::Block{glim::toolkit::Custom{Probe{seen}}}
    );
    glim::toolkit::place(tree, {0, 720, 0, 480});
    assert(seen == 0x123456ff);
  }

  // Probe: one command surface; every answer ends in ok/err.
  {
    namespace host = glim::toolkit::host;
    host::TestApp app;
    app.w = 96;
    app.h = 32;
    app.build = [](const glim::toolkit::Engine&) { return glim::toolkit::lines("Probe"); };
    const std::string dir =
      (std::filesystem::temp_directory_path() / "glim-host-test-probe").string();
    std::ostringstream out;
    host::Probe probe(app, out);
    assert(probe.exec("out " + dir));
    assert(probe.exec("snap " + dir + "-ref.png cpu"));
    assert(probe.exec("ref " + dir + "-ref.png"));
    assert(probe.exec("region all 0 0 96 32"));
    assert(probe.exec("compare self"));
    const std::string s = out.str();
    assert(s.find("region all mad=0.00") != std::string::npos);
    assert(s.find("over2=0") != std::string::npos);
    assert(s.find("ok\n") != std::string::npos);
    assert(probe.exec("hit 2 2"));
    assert(probe.exec("expect Probe"));
    assert(!probe.exec("expect Missing"));
    assert(!probe.exec("no-such-command"));
    assert(out.str().rfind("err\n") == out.str().size() - 4);
    assert(probe.exec("encode"));
    assert(out.str().find("shape GlyphRun count=") != std::string::npos);
    assert(probe.exec("bbox cur 0 0 96 32 bright"));
    assert(probe.exec("prof ref row 16"));
    assert(host::probeLineFromE2e("tap:i:1") == "tap i 1");
    assert(host::probeLineFromE2e("wheel:1,2,3,4") == "wheel 1 2 3 4");
    assert(host::probeLineFromE2e("~FRAME") == "expect FRAME");
    assert(host::probeLineFromE2e("snap:/a,b.png") == "snap /a,b.png");

    // Measurement commands answer about the image they name.
    const auto said = [&](const std::string& cmd, const std::string& want) {
      const std::size_t from = out.str().size();
      const bool ok = probe.exec(cmd);
      return ok && out.str().find(want, from) != std::string::npos;
    };
    assert(said("render", "ok"));
    assert(said("pick cur 0 0", "pick #"));
    assert(!probe.exec("pick cur 500 0"));
    assert(said("color cur 0 0 96 32", "color ink="));
    assert(said("item word 0 0 96 32 bright", "ok"));
    assert(said("items", "items matched=1 mean_abs_px=0.00"));
    assert(said("zoom 0 0 32 16 2 8", "mad=0.00"));
    assert(said("ruler ref 0 0 32 16 2", "ruler "));
    assert(said("prof cur row 16 0 95 raw", "peaks"));
    assert(said("runs cur row 16 0 95 bright", "runs"));
    assert(!probe.exec("runs cur row 16 0 95"));
    assert(said("ray cur 48 16 0 0 20", "ray"));
    assert(said("ring cur 48 16 10 bright", "ring"));
    assert(said("bbox cur 0 0 1 1 dim", "bbox"));
    assert(!probe.exec("bbox nope 0 0 1 1 dim"));
    assert(said("tree", "Probe"));
    assert(probe.exec("a11y"));
    assert(said("stats", "ops"));
    assert(said("ops", "ops total="));
    assert(probe.exec("tops"));
    assert(said("bench 2", "bench frames=2"));
    // Headless GPU is optional on CI runners; when present it must report.
    const bool gpuBench = probe.exec("bench 2 gpu");
    assert(!gpuBench || out.str().find("bench gpu frames=2") != std::string::npos);
    assert(said("hit 2 2", "box="));
    assert(probe.exec("tap 2 2") && probe.exec("tap i 0") && probe.exec("key Next"));
    assert(!probe.exec("key NoSuchKey"));
    assert(probe.exec("wheel 10 10 0 -5") && probe.exec("step 0.1"));
    assert(said("size 120 40", "ok"));
    assert(said("history", "ok"));
    assert(said("help", "ok"));
    assert(probe.exec("# comment") && probe.exec(""));
    std::istringstream script("render\nbad-command\nrender\nquit\nrender\n");
    assert(!probe.run(script, false));

    host::Probe bare(app, out);
    assert(!bare.exec("items") && !bare.exec("zoom 0 0 8 8"));
    assert(!bare.exec("ref " + dir + "/missing.png"));
    assert(!bare.exec("item x 0 0 8 8 nomask"));
    std::filesystem::remove_all(dir);
    std::filesystem::remove(dir + "-ref.png");
  }

  // The a11y contract: every node advertising a screen reader's steps
  // moves the store on them. Allowed kinds must still ignore them, so the
  // allowlist only shrinks.
  {
    namespace host = glim::toolkit::host;
    namespace tk = glim::toolkit;
    host::TestApp app;
    app.w = 300;
    app.h = 80;
    app.build = [](const tk::Engine& e) {
      tk::State<float> v = tk::rootScope(e).state("level", 0.0f);
      return tk::column(
        tk::slider({.value = v, .lo = 0, .hi = 10, .step = 1, .width = 200}),
        tk::Block{tk::Custom{Deaf{}}}
      );
    };
    std::ostringstream out;
    host::Probe probe(app, out);
    const auto said = [&](const std::string& cmd, bool ok, const std::string& want) {
      const std::size_t from = out.str().size();
      return probe.exec(cmd) == ok && out.str().find(want, from) != std::string::npos;
    };
    assert(said("a11y-contract", false, "adjustable Deaf ignores"));
    assert(said("a11y-contract", false, "adjustable Slider moves"));
    assert(said("a11y-contract Deaf", true, "adjustable Deaf ignores (allowed)"));
    assert(said("a11y-contract Deaf Slider", false, "allowed Slider moves"));
    assert(said("a11y-contract Deaf Missing", false, "allowed Missing not found"));
    assert(host::probeLineFromE2e("a11y-contract:Deaf") == "a11y-contract Deaf");
  }

  // Headless driver: every flag writes what it promises; soak passes
  // on a static tree.
  {
    namespace host = glim::toolkit::host;
    namespace fs = std::filesystem;
    host::TestApp app;
    app.w = 96;
    app.h = 32;
    app.build = [](const glim::toolkit::Engine&) { return glim::toolkit::lines("Driver"); };
    const fs::path dir = fs::temp_directory_path() / "glim-host-test-e2e";
    fs::create_directories(dir);
    const auto flagsOf = [](std::vector<std::string> args) {
      args.insert(args.begin(), "app");
      std::vector<char*> argv;
      for (std::string& a : args) argv.push_back(a.data());
      return host::parseE2e(static_cast<int>(argv.size()), argv.data());
    };
    const host::E2eFlags f = flagsOf(
      {"--e2e=step:0.1;~Driver",
       "--soak",
       "3",
       "--trace-frames=4",
       "--trace-out",
       (dir / "trace.csv").string(),
       "--trace-json=" + (dir / "trace.json").string(),
       "--snapshot",
       (dir / "snap.png").string(),
       "--dump-ops",
       (dir / "ops.bin").string(),
       "--drive=d.drive",
       "--drive-trace=d.json"}
    );
    assert(f.any() && f.soak == 3 && f.traceFrames == 4);
    assert(f.drive == "d.drive" && f.driveTrace == "d.json");
    assert(host::runE2e(app, f) == 0);
    for (const char* name : {"trace.csv", "trace.json", "snap.png", "ops.bin"})
      assert(fs::file_size(dir / name) > 0);
    std::ifstream csv(dir / "trace.csv");
    std::string header;
    std::getline(csv, header);
    assert(header == "frame,buildMs,recordMs,encodeMs,ops,rev");
    assert(flagsOf({"--soak"}).soak == 60 && flagsOf({"--trace-frames"}).traceFrames == 60);
    assert(flagsOf({"-h"}).help && !flagsOf({"--startup"}).any());
    assert(host::runE2e(app, flagsOf({"--e2e", "~Missing"})) == 1);
    assert(host::runE2e(app, flagsOf({"--probe", (dir / "none.probe").string()})) == 1);
    { std::ofstream(dir / "ok.probe") << "# probe\nexpect Driver\n"; }
    assert(host::runE2e(app, flagsOf({"--probe", (dir / "ok.probe").string()})) == 0);
    assert(host::runE2e(app, flagsOf({"--trace-frames=1", "--trace-out=/no/such/dir/x.csv"})) == 1);
    fs::remove_all(dir);
  }

  // A paint hook replaces the tree and sees the stepped clock.
  {
    namespace host = glim::toolkit::host;
    host::TestApp t;
    t.w = 8;
    t.h = 8;
    t.build = [](const glim::toolkit::Engine&) { return glim::toolkit::Block{}; };
    float seen = -1.f;
    t.paint = [&](glim::paint::Context& ctx, glim::Vec2 size, float now) {
      seen = now;
      ctx.setFillColor(0xff0000ffu);
      ctx.fill(glim::Rect::fromSize(size));
    };
    t.step(0.5f);
    glim::paint::Context ctx;
    t.recordScene(ctx);
    std::vector<std::uint8_t> px(8 * 8 * 4);
    glim::paint::rasterScene(ctx.scene(), 8, 8, px.data());
    assert(seen == 0.5f && px[0] == 255 && px[1] == 0);
  }

  // Pointer steps: an unpressed move hovers; a move between down and up
  // drags, so a slider pressed at its left end follows to its right end.
  {
    namespace host = glim::toolkit::host;
    namespace tk = glim::toolkit;
    host::TestApp t;
    t.w = 200;
    t.h = 100;
    std::optional<glim::Vec2> over;
    int hovers = 0;
    t.build = [&](const tk::Engine&) {
      return tk::slider(
        {.value = t.store.state("v", 0.0f), .width = 100},
        tk::hover([&](std::optional<glim::Vec2> at) {
          over = at;
          ++hovers;
        })
      );
    };
    const float y = tk::Slider::kHeight / 2;
    t.pointer(host::PointerPhase::Move, 50, y);
    assert(over && hovers == 1);
    t.pointer(host::PointerPhase::Move, 150, 80);
    assert(!over && hovers == 2);
    t.pointer(host::PointerPhase::Down, 2, y);
    const float pressed = *t.store.state("v", 0.0f);
    t.pointer(host::PointerPhase::Move, 98, y);
    const float dragged = *t.store.state("v", 0.0f);
    t.pointer(host::PointerPhase::Up, 98, y);
    assert(pressed < 0.1f && dragged > 0.9f && !t.pressed);
  }

  // Drive scripts: a timeline of shell events; any bad line rejects
  // the whole script.
  {
    namespace host = glim::toolkit::host;
    using glim::shell::EventType;
    const host::DriveScript s = host::parseDriveScript(
      "# warm up\n"
      "wait 1\n"
      "click 10 20 2 0.2   # two taps\n"
      "drag 0 0 100 50 0.5 10\n"
      "key right\n"
    );
    assert(s.error.empty());
    // 2 clicks (down+up) + drag (down, 5 moves, up) + key.
    assert(s.steps.size() == 4 + 7 + 1);
    assert(s.steps[0].event.type() == EventType::PointerDown && s.steps[0].at == 1.0f);
    assert(s.steps[0].event.x() == 10.0f && s.steps[0].event.y() == 20.0f);
    assert(s.steps[1].event.type() == EventType::PointerUp && s.steps[1].at > 1.0f);
    assert(std::fabs(s.steps[2].at - 1.2f) < 1e-5f);
    const auto& dragEnd = s.steps[10];
    assert(dragEnd.event.type() == EventType::PointerUp && dragEnd.event.x() == 100.0f);
    assert(std::fabs(dragEnd.at - 1.9f) < 1e-5f);
    assert(s.steps[9].event.type() == EventType::PointerMove && s.steps[9].event.y() == 50.0f);
    assert(
      s.steps[11].event.type() == EventType::KeyDown && s.steps[11].event.key() == Key::DpadRight
    );
    for (std::size_t i = 1; i < s.steps.size(); ++i) assert(s.steps[i].at >= s.steps[i - 1].at);
    assert(!host::parseDriveScript("click 1\n").error.empty());
    assert(!host::parseDriveScript("wait 1\nfly 2\n").error.empty());
    assert(host::parseDriveScript("wait 1\nfly 2\n").steps.empty());
    assert(!host::parseDriveScript("key warp\n").error.empty());

    // Hover sweeps move with no button down; a resize carries the size.
    const host::DriveScript h = host::parseDriveScript("hover 0 5 100 5 0.5 10\nresize 800 600\n");
    assert(h.error.empty() && h.steps.size() == 5 + 1);
    for (std::size_t i = 0; i < 5; ++i) {
      assert(h.steps[i].event.type() == EventType::PointerMove);
      assert(h.steps[i].event.button() == glim::shell::PointerButton::None);
    }
    assert(h.steps[4].event.x() == 100.0f && std::fabs(h.steps[4].at - 0.5f) < 1e-5f);
    assert(h.steps[5].event.type() == EventType::WindowResized);
    assert(h.steps[5].event.width() == 800 && h.steps[5].event.height() == 600);
    assert(!host::parseDriveScript("hover 1 2 3\n").error.empty());
    assert(!host::parseDriveScript("resize 0 600\n").error.empty());

    // Report: percentiles over what was recorded; a long wait or a
    // frozen frame is a stall.
    host::DriveReport r;
    host::FrameTelemetry t;
    t.frameMs = 16.7f;
    t.buildMs = 1.0f;
    t.recordMs = 1.0f;
    t.encodeMs = 3.0f;
    t.stats.acquireMs = 2.0f;
    t.stats.gpuMs = 4.0f;
    for (int i = 0; i < 10; ++i) {
      r.event(i * 10.0f, EventType::PointerDown, 1.0f, 0.5f);
      r.paint(i * 16.7f, t);
    }
    assert(!r.stalled());
    const std::string sum = r.summary();
    assert(sum.find("10 events, 10 paints") != std::string::npos);
    assert(sum.find("0 events lagged, 0 frame gaps") != std::string::npos);
    assert(sum.find("  gpu      p50    4.00") != std::string::npos);
    assert(r.traceJson().find("\"name\":\"down\"") != std::string::npos);
    host::DriveReport kinds;
    for (EventType k :
         {EventType::PointerMove, EventType::PointerUp, EventType::KeyDown, EventType::Frame})
      kinds.event(0.0f, k, 0.0f, 0.0f);
    const std::string kindsJson = kinds.traceJson();
    for (const char* name : {"move", "up", "key", "other"})
      assert(kindsJson.find(std::string("\"name\":\"") + name + "\"") != std::string::npos);

    // Loading: a missing or bad script yields no run; a good one finishes
    // and writes its trace.
    namespace fs = std::filesystem;
    const fs::path drive = fs::temp_directory_path() / "glim-host-test.drive";
    const fs::path trace = fs::temp_directory_path() / "glim-host-test-drive.json";
    assert(!host::DriveRun::load((fs::temp_directory_path() / "no-such.drive").c_str()));
    std::ofstream(drive) << "fly 1\n";
    assert(!host::DriveRun::load(drive.c_str()));
    std::ofstream(drive) << "wait 0.1\n";
    const std::unique_ptr<host::DriveRun> run = host::DriveRun::load(drive.c_str());
    assert(run);
    run->paint(t);
    assert(run->finish(trace.c_str()) && fs::file_size(trace) > 0);
    fs::remove(drive);
    fs::remove(trace);
    host::DriveReport late = r;
    late.event(200.0f, EventType::PointerUp, 450.0f, 0.5f);
    assert(late.stalled() && late.summary().find("1 events lagged") != std::string::npos);
    host::DriveReport frozen = r;
    t.frameMs = 1000.0f;
    frozen.paint(1200.0f, t);
    assert(frozen.stalled() && frozen.summary().find("1 frame gaps") != std::string::npos);
  }

  {
    // Input to screen: a paint shows the first input dispatched since the
    // paint before it, until its drawable is presented; a frame shown
    // more than 1.5 refreshes after the last one dropped.
    namespace host = glim::toolkit::host;
    using glim::shell::EventType;
    const auto line = [](const std::string& s, const char* name) {
      return s.substr(s.find(name), s.find('\n', s.find(name)) - s.find(name));
    };
    host::DriveReport r;
    const host::FrameTelemetry t;
    r.event(0.0f, EventType::PointerMove, 0.0f, 0.0f);
    r.event(8.0f, EventType::PointerMove, 0.0f, 0.0f);
    r.paint(10.0f, t);
    r.event(16.0f, EventType::PointerMove, 0.0f, 0.0f);
    r.event(20.0f, EventType::PointerMove, 0.0f, 0.0f);
    r.paint(27.0f, t);
    r.paint(44.0f, t);  // an animation frame: no input in it
    r.event(50.0f, EventType::PointerMove, 0.0f, 0.0f);
    r.paint(60.0f, t);
    assert(r.summary().find("present") == std::string::npos);
    r.presented(0, 12.0f, 40.0f);
    r.presented(1, 29.0f, 56.7f);
    r.presented(2, 46.0f, 73.4f);
    r.presented(3, 62.0f, 106.8f);
    r.presented(9, 0.0f, 0.0f);
    const std::string sum = r.summary();
    assert(line(sum, "present").find("p50   40.70") != std::string::npos);
    assert(line(sum, "present").find("max   56.80") != std::string::npos);
    assert(line(sum, "queue").find("p50   28.00") != std::string::npos);
    assert(sum.find("drops    1 of 3 input frames") != std::string::npos);
    assert(r.traceJson().find("\"presentedMs\":40.0") != std::string::npos);

    // No presented time: the GPU end plus one refresh stands in.
    host::DriveReport headless;
    headless.event(0.0f, EventType::PointerDown, 0.0f, 0.0f);
    headless.paint(5.0f, t);
    headless.presented(0, 10.0f, -1.0f);
    const std::string guessed = headless.summary();
    assert(line(guessed, "present").find("p50   26.67") != std::string::npos);
    assert(guessed.find("queue") == std::string::npos);
  }

  {
    // A frame that found no drawable (the layer timed out) leaves the
    // screen dirty: the next frame paints it instead of losing it.
    glim::toolkit::Screen screen;
    glim::toolkit::Store store;
    glim::toolkit::host::settlePaint(screen, store.revision(), true);
    assert(!screen.needsPaint(store));
    glim::toolkit::host::settlePaint(screen, store.revision(), false);
    assert(screen.needsPaint(store));
    glim::toolkit::host::settlePaint(screen, store.revision(), true);
    assert(!screen.needsPaint(store));
  }

  {
    // Motion steps on the display link's stamps, one refresh apart,
    // however late and bunched the main thread ran the frames.
    using namespace std::chrono;
    const steady_clock::time_point t0{seconds(10)};
    glim::toolkit::host::FrameClock frames(t0);
    glim::toolkit::Clock motion;
    const glim::toolkit::Tween fade{0.f, 1.f, 0.f, 0.1f, glim::toolkit::Ease::Linear};
    const milliseconds ran[] = {5ms, 40ms, 41ms, 42ms, 90ms, 91ms};
    for (int i = 0; i < 6; ++i) {
      motion.advance(frames.tick(t0 + (i + 1) * microseconds(16667), t0 + ran[i]));
      assert(std::fabs(fade.at(motion.now) - (i + 1) / 6.f) < 1e-3f);
    }
    // The loop's own interval: none for the first tick, however long the
    // startup before it took, so a slow launch is no frame gap.
    glim::toolkit::host::TickInterval loop;
    assert(loop.tick(t0 + seconds(3)) == 0.f);
    assert(std::fabs(loop.tick(t0 + seconds(3) + 17ms) - 17.f) < 1e-3f);

    // An unstamped tick follows the wall clock and never steps back.
    assert(frames.tick({}, t0 + 50ms) == 0.f);
    assert(std::fabs(frames.tick({}, t0 + 150ms) - 0.05f) < 1e-4f);
  }

  {
    namespace host = glim::toolkit::host;
    host::StartupReport r;
    r.markAt("launch", 10.0);
    r.markAt("record", 35.5);
    r.markAt("presented", 40.0);
    assert(r.totalMs() == 40.0);
    assert(
      r.summary() ==
      "startup launch           10.0\n"
      "startup record           25.5\n"
      "startup presented         4.5\n"
      "startup total            40.0\n"
    );
    assert(host::processUptimeMs() > 0.0);

    auto startupOf = [](const char* flag) {
      char app[] = "app";
      std::string arg = flag;
      char* argv[] = {app, arg.data()};
      return host::parseE2e(2, argv).startup;
    };
    assert(startupOf("--startup") == host::StartupUntil::Presented);
    assert(startupOf("--startup-encoded") == host::StartupUntil::Encoded);
    assert(startupOf("--stats") == host::StartupUntil::Off);
  }

  {
    namespace host = glim::toolkit::host;
    const auto admitted = [](float fps) {
      host::FramePacer pacer;
      int count = 0;
      for (int i = 0; i < 60; ++i) {
        count += pacer.admit(i / 60.0 + (i % 2 ? 0.0004 : -0.0004), fps) ? 1 : 0;
      }
      return count;
    };
    assert(admitted(0.f) == 60);
    assert(admitted(60.f) == 60);
    assert(admitted(30.f) == 30);
    assert(admitted(20.f) == 20);

    host::PowerPolicy policy;
    assert(host::targetFps(policy) == 0.f);
    bool low = false;
    policy.lowPower = [&low] { return low; };
    assert(host::targetFps(policy) == 0.f);
    low = true;
    assert(host::targetFps(policy) == 30.f);
    policy.maxFps = 24.f;
    assert(host::targetFps(policy) == 24.f);
    policy.maxFps = 50.f;
    assert(host::targetFps(policy) == 30.f);
    low = false;
    assert(host::targetFps(policy) == 50.f);
  }

  {
    namespace host = glim::toolkit::host;
    const std::string path =
      (std::filesystem::temp_directory_path() / "glim-host-test.crash").string();
    std::filesystem::remove(path);
    assert(!host::takeCrashReport(path));

    const auto crashChild = [&](int signal, bool chained) {
      const pid_t pid = fork();
      if (pid == 0) {
        if (chained) {
          ::signal(signal, [](int) { std::exit(42); });
        }
        if (!host::installCrashHandler(path)) _exit(3);
        raise(signal);
        _exit(4);
      }
      int status = 0;
      waitpid(pid, &status, 0);
      return status;
    };

    const int killed = crashChild(SIGSEGV, false);
    assert(WIFSIGNALED(killed) && WTERMSIG(killed) == SIGSEGV);
    const auto report = host::takeCrashReport(path);
    assert(report && report->rfind("glim crash\nsignal 11\n#0 0x", 0) == 0);
    assert(report->find("glim-toolkit-host-test +0x") != std::string::npos);
    assert(!host::takeCrashReport(path));

    const int chained = crashChild(SIGABRT, true);
    assert(WIFEXITED(chained) && WEXITSTATUS(chained) == 42);
    const auto aborted = host::takeCrashReport(path);
    assert(aborted && aborted->find("signal 6\n") != std::string::npos);
  }

  std::cout << "host_test ok\n";
  return EXIT_SUCCESS;
}
