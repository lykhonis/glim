#include <glim/shell/ImeEdits.h>
#include <glim/shell/RunLoop.h>
#include <glim/shell/TextKeys.h>
#include <glim/shell/Window.h>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Display.h"

#ifdef GLIM_HAS_TEXT_INPUT_V3
#include <wayland-client.h>

#include "text-input-unstable-v3-client-protocol.h"
#endif

namespace glim::shell {

namespace {

// The seat's IME client. Events build up an update the compositor applies
// atomically on done; the field state is what the toolkit last published.
struct Ime {
  TextInputState state;
  TextInputCallback callback;
  ImeUpdate pending;
  // Where a middle press waits for the field it focused.
  std::optional<Vec2> primaryPaste;
  bool entered = false;
  bool enabled = false;
#ifdef GLIM_HAS_TEXT_INPUT_V3
  zwp_text_input_v3* input = nullptr;
#endif
};

thread_local Ime gIme;

void apply(const std::vector<TextInputChange>& changes) {
  if (!gIme.callback) return;
  for (const TextInputChange& c : changes) gIme.callback(c);
}

void apply(const TextInputChange& change) {
  if (gIme.callback) gIme.callback(change);
}

bool contains(const Rect& r, Vec2 p) {
  return p.x >= r.origin.x && p.y >= r.origin.y && p.x < r.origin.x + r.size.x &&
         p.y < r.origin.y + r.size.y;
}

// The toolkit publishes the field a press focused at its next paint, so the
// paste waits for that state and runs after the paint.
void settlePrimaryPaste() {
  const std::optional<Vec2> at = std::exchange(gIme.primaryPaste, std::nullopt);
  if (!at || !gIme.state.active || !contains(gIme.state.field, *at)) return;
  RunLoop().scheduleTask([](RunLoop::TaskContext&) {
    if (gIme.state.active)
      apply(TextInputChange{.op = TextInputOp::Paste, .source = ClipboardSource::Primary});
  });
}

// A new selection in the field becomes the seat's primary selection.
void offerPrimary(const TextInputState& before, const TextInputState& after) {
  if (after.copyable && after.copyable != before.copyable) {
    detail::writePrimarySelection(*after.copyable);
  }
}

#ifdef GLIM_HAS_TEXT_INPUT_V3
// text-input-v3 caps surrounding text at 4000 bytes; a longer value
// sends none rather than a window the IME would misplace.
constexpr std::size_t kSurroundingMax = 4000;

void sendState() {
  zwp_text_input_v3* in = gIme.input;
  const TextInputState& s = gIme.state;
  if (!in || !gIme.entered) return;
  if (!s.active) {
    if (gIme.enabled) {
      zwp_text_input_v3_disable(in);
      zwp_text_input_v3_commit(in);
      gIme.enabled = false;
    }
    return;
  }
  if (!gIme.enabled) {
    zwp_text_input_v3_enable(in);
    gIme.enabled = true;
  }
  if (!s.secure && s.text.size() < kSurroundingMax) {
    const auto anchor = static_cast<int32_t>(s.selection.start);
    const auto cursor = static_cast<int32_t>(s.selection.start + s.selection.length);
    zwp_text_input_v3_set_surrounding_text(in, s.text.c_str(), cursor, anchor);
  }
  zwp_text_input_v3_set_content_type(
    in,
    s.secure
      ? ZWP_TEXT_INPUT_V3_CONTENT_HINT_SENSITIVE_DATA | ZWP_TEXT_INPUT_V3_CONTENT_HINT_HIDDEN_TEXT
      : ZWP_TEXT_INPUT_V3_CONTENT_HINT_NONE,
    s.secure ? ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_PASSWORD : ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_NORMAL
  );
  zwp_text_input_v3_set_cursor_rectangle(
    in,
    static_cast<int32_t>(s.caret.origin.x),
    static_cast<int32_t>(s.caret.origin.y),
    static_cast<int32_t>(s.caret.size.x),
    static_cast<int32_t>(s.caret.size.y)
  );
  zwp_text_input_v3_commit(in);
}

void enter(void*, zwp_text_input_v3*, wl_surface*) {
  gIme.entered = true;
  gIme.enabled = false;
  sendState();
}

void leave(void*, zwp_text_input_v3*, wl_surface*) {
  gIme.entered = false;
  gIme.enabled = false;
}

void preedit(void*, zwp_text_input_v3*, const char* text, int32_t begin, int32_t) {
  gIme.pending.preedit = text ? text : "";
  gIme.pending.preeditCursor = begin;
}

void commitString(void*, zwp_text_input_v3*, const char* text) {
  gIme.pending.commit = text ? text : "";
}

void deleteSurrounding(void*, zwp_text_input_v3*, uint32_t before, uint32_t after) {
  gIme.pending.deleteBefore = before;
  gIme.pending.deleteAfter = after;
}

void done(void*, zwp_text_input_v3*, uint32_t) {
  ImeUpdate update = std::exchange(gIme.pending, {});
  if (!gIme.state.active) return;
  apply(imeUpdate(gIme.state, std::move(update)));
}

const zwp_text_input_v3_listener kListener = [] {
  zwp_text_input_v3_listener l{};
  l.enter = enter;
  l.leave = leave;
  l.preedit_string = preedit;
  l.commit_string = commitString;
  l.delete_surrounding_text = deleteSurrounding;
  l.done = done;
  return l;
}();

void ensureInput() {
  detail::Wayland& wl = detail::wayland();
  if (gIme.input || !wl.textInputs || !wl.seat) return;
  gIme.input = zwp_text_input_manager_v3_get_text_input(wl.textInputs, wl.seat);
  zwp_text_input_v3_add_listener(gIme.input, &kListener, nullptr);
}
#endif

}  // namespace

namespace detail {

void textInputDisconnect() {
#ifdef GLIM_HAS_TEXT_INPUT_V3
  if (gIme.input) zwp_text_input_v3_destroy(gIme.input);
#endif
  gIme = {};
}

bool textKeyDown(const TextKeyChord& chord) {
  if (!gIme.state.active) return false;
  const std::optional<TextInputChange> command = textKeyCommand(chord, gIme.state.multiline);
  if (!command) return false;
  apply(*command);
  return true;
}

void pastePrimaryAt(float x, float y) { gIme.primaryPaste = Vec2{x, y}; }

}  // namespace detail

void Window::setTextInput(TextInputState state) {
  const bool same = sameTextInput(state, gIme.state);
  TextInputState before = std::exchange(gIme.state, std::move(state));
  settlePrimaryPaste();
  if (same) return;
  offerPrimary(before, gIme.state);
#ifdef GLIM_HAS_TEXT_INPUT_V3
  sendState();
#endif
}

void Window::setTextInputCallback(TextInputCallback callback) {
  gIme.callback = std::move(callback);
#ifdef GLIM_HAS_TEXT_INPUT_V3
  ensureInput();
#endif
}

}  // namespace glim::shell
