#include <string>
#include <vector>

#include "test_helpers.h"

namespace {

// Who heard each key, in order; each handler answers a fixed result.
struct Heard {
  std::vector<std::string> by;
  OnKey as(std::string name, KeyResult result) {
    return [this, name, result](const KeyPress&) {
      by.push_back(name);
      return result;
    };
  }
};

// Takes every key press itself, like an element with its own key handling.
struct Eater {
  const char* kind() const { return "Eater"; }
  Box place(Constraints c, const Engine&) const { return resolveSize(40.0f, 20.0f, c); }
  bool handle(const Event& ev) const { return ev.is<KeyPress>(); }
};

using Names = std::vector<std::string>;

}  // namespace

void test_keys() {
  // Bubbling: the focused node's own onKey first, then each ancestor up to
  // the root. Pass and Seen go on; Consumed stops.
  {
    for (const auto& [parent, want, result] : std::vector<std::tuple<KeyResult, Names, KeyResult>>{
           {KeyResult::Pass, {"self", "parent", "root"}, KeyResult::Pass},
           {KeyResult::Seen, {"self", "parent", "root"}, KeyResult::Seen},
           {KeyResult::Consumed, {"self", "parent"}, KeyResult::Consumed},
         }) {
      Heard h;
      Block tree = column(
        onKey(h.as("root", KeyResult::Pass)),
        column(
          onKey(h.as("parent", parent)),
          tap(
            lines("a"), [] {}, onKey(h.as("self", KeyResult::Pass))
          )
        )
      );
      const Box tb = place(tree, {0, 720, 0, 480});
      const KeyDelivery d = deliverKey(tree, tb, 0, Key::Cancel);
      assert(h.by == want && d.result == result && d.focus == 0);
    }
  }

  // Seen and Consumed keep the built-in focus move from running; Pass lets it.
  {
    for (const auto& [answer, moved] : std::vector<std::pair<KeyResult, int>>{
           {KeyResult::Pass, 1}, {KeyResult::Seen, 0}, {KeyResult::Consumed, 0}
         }) {
      Heard h;
      Block tree =
        row(gap(0), onKey(h.as("row", answer)), tap(lines("a"), [] {}), tap(lines("b"), [] {}));
      const Box tb = place(tree, {0, 720, 0, 480});
      const KeyDelivery d = deliverKey(tree, tb, 0, Key::Right);
      assert(h.by == Names{"row"} && d.focus == moved && d.result == answer);
    }
  }

  // An element that takes the key itself beats every onKey above it.
  {
    Heard h;
    Block tree = column(onKey(h.as("root", KeyResult::Consumed)), Eater{});
    const Box tb = place(tree, {0, 720, 0, 480});
    const KeyDelivery d = deliverKey(tree, tb, 0, Key::Cancel);
    assert(h.by.empty() && d.result == KeyResult::Consumed);
  }

  // Nothing focused: the root's onKey alone hears it, and focus stays put.
  {
    Heard h;
    Block tree = column(
      onKey(h.as("root", KeyResult::Consumed)),
      column(onKey(h.as("inner", KeyResult::Pass)), tap(lines("a"), [] {}))
    );
    const Box tb = place(tree, {0, 720, 0, 480});
    const KeyDelivery d = deliverKey(tree, tb, -1, Key::Cancel);
    assert(h.by == Names{"root"} && d.focus == -1 && d.result == KeyResult::Consumed);
    // With no focusables at all, the root still hears it.
    Heard bare;
    Block lone = column(onKey(bare.as("root", KeyResult::Consumed)), lines("x"));
    const Box lb = place(lone, {0, 720, 0, 480});
    assert(deliverKey(lone, lb, -1, Key::Cancel).result == KeyResult::Consumed);
    assert(bare.by == Names{"root"});
    // A navigation key the root passes still lands on the first item.
    Heard nav;
    Block items = column(
      onKey(nav.as("root", KeyResult::Pass)), tap(lines("a"), [] {}), tap(lines("b"), [] {})
    );
    const Box ib = place(items, {0, 720, 0, 480});
    assert(deliverKey(items, ib, -1, Key::Down).focus == 0 && nav.by == Names{"root"});
  }

  // Activate stays its own event: no onKey hears it.
  {
    Heard h;
    int tapped = 0;
    Block tree =
      column(onKey(h.as("root", KeyResult::Consumed)), tap(lines("a"), [&] { ++tapped; }));
    const Box tb = place(tree, {0, 720, 0, 480});
    deliverKey(tree, tb, 0, Key::Activate);
    assert(tapped == 1 && h.by.empty());
    // Nor with nothing focused: it activates the first item, as before.
    assert(deliverKey(tree, tb, -1, Key::Activate).focus == 0);
    assert(tapped == 2 && h.by.empty());
  }

  // Cancel in a text field does nothing there and goes on to its parent.
  {
    Store store;
    Engine e;
    e.store = store;
    State<TextEdit> value = rootScope(e).state("name", TextEdit{.text = "draft"});
    Heard h;
    Block tree =
      column(onKey(h.as("form", KeyResult::Consumed)), textField({.value = value, .width = 200}));
    const Box tb = e.place(tree, {0, 720, 0, 480});
    Screen screen;
    screen.focus = 0;
    assert(screen.key(tree, tb, Key::Cancel, e));
    assert(h.by == Names{"form"} && value->text == "draft" && screen.focus == 0);
  }

  // Cancel closes an open edit menu first; nothing else hears it.
  {
    Heard h;
    Block tree = column(onKey(h.as("root", KeyResult::Pass)), tap(lines("a"), [] {}));
    const Box tb = place(tree, {0, 720, 0, 480});
    Screen screen;
    screen.focus = 0;
    screen.menuAt = glim::Vec2{10, 10};
    assert(screen.key(tree, tb, Key::Cancel));
    assert(!screen.menuAt && h.by.empty());
    // Once it is closed, Cancel routes as usual; a pass changes nothing.
    assert(!screen.key(tree, tb, Key::Cancel) && h.by == Names{"root"});
  }
}
