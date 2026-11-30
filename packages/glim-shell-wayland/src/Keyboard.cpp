#include <glim/shell/Event.h>
#include <glim/shell/Window.h>

#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include <iostream>
#include <optional>

#include "Display.h"

namespace glim::shell::detail {
namespace {

// The keymap the compositor sent and the modifiers it last reported.
struct Keyboard {
  wl_keyboard* keyboard = nullptr;
  xkb_context* context = nullptr;
  xkb_keymap* keymap = nullptr;
  xkb_state* state = nullptr;
  wl_surface* focus = nullptr;
};

thread_local Keyboard gKeyboard;

// xkb numbers keys from 8, evdev from 0.
constexpr uint32_t kXkbKeyOffset = 8;

Key mapKey(uint32_t code) {
  switch (code) {
    case KEY_ENTER:
      return Key::Enter;
    case KEY_ESC:
      return Key::Escape;
    case KEY_BACKSPACE:
      return Key::Back;
    case KEY_UP:
      return Key::DpadUp;
    case KEY_DOWN:
      return Key::DpadDown;
    case KEY_LEFT:
      return Key::DpadLeft;
    case KEY_RIGHT:
      return Key::DpadRight;
    default:
      return Key::Unknown;
  }
}

std::optional<TextKey> textKey(xkb_keysym_t sym) {
  switch (xkb_keysym_to_lower(sym)) {
    case XKB_KEY_Left:
    case XKB_KEY_KP_Left:
      return TextKey::Left;
    case XKB_KEY_Right:
    case XKB_KEY_KP_Right:
      return TextKey::Right;
    case XKB_KEY_Up:
    case XKB_KEY_KP_Up:
      return TextKey::Up;
    case XKB_KEY_Down:
    case XKB_KEY_KP_Down:
      return TextKey::Down;
    case XKB_KEY_Home:
    case XKB_KEY_KP_Home:
      return TextKey::Home;
    case XKB_KEY_End:
    case XKB_KEY_KP_End:
      return TextKey::End;
    case XKB_KEY_BackSpace:
      return TextKey::Backspace;
    case XKB_KEY_Delete:
    case XKB_KEY_KP_Delete:
      return TextKey::Delete;
    case XKB_KEY_Insert:
    case XKB_KEY_KP_Insert:
      return TextKey::Insert;
    case XKB_KEY_a:
      return TextKey::A;
    case XKB_KEY_c:
      return TextKey::C;
    case XKB_KEY_v:
      return TextKey::V;
    case XKB_KEY_x:
      return TextKey::X;
    case XKB_KEY_y:
      return TextKey::Y;
    case XKB_KEY_z:
      return TextKey::Z;
    default:
      return std::nullopt;
  }
}

bool modifierActive(const char* name) {
  return gKeyboard.state &&
         xkb_state_mod_name_is_active(gKeyboard.state, name, XKB_STATE_MODS_EFFECTIVE) > 0;
}

std::optional<TextKeyChord> textChord(uint32_t code) {
  if (!gKeyboard.state) return std::nullopt;
  const std::optional<TextKey> key =
    textKey(xkb_state_key_get_one_sym(gKeyboard.state, code + kXkbKeyOffset));
  if (!key) return std::nullopt;
  return TextKeyChord{
    .key = *key,
    .shift = modifierActive(XKB_MOD_NAME_SHIFT),
    .ctrl = modifierActive(XKB_MOD_NAME_CTRL),
    .alt = modifierActive(XKB_MOD_NAME_ALT),
  };
}

void dropKeymap() {
  if (gKeyboard.state) xkb_state_unref(gKeyboard.state);
  if (gKeyboard.keymap) xkb_keymap_unref(gKeyboard.keymap);
  gKeyboard.state = nullptr;
  gKeyboard.keymap = nullptr;
}

// The compositor's keymap, or null when it does not map or compile.
xkb_keymap* compileKeymap(int32_t fd, uint32_t size) {
  void* text = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
  if (text == MAP_FAILED) return nullptr;
  if (!gKeyboard.context) gKeyboard.context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  // mmap's bytes are the NUL-terminated keymap text.
  xkb_keymap* keymap = gKeyboard.context ? xkb_keymap_new_from_string(
                                             gKeyboard.context,
                                             static_cast<const char*>(text),
                                             XKB_KEYMAP_FORMAT_TEXT_V1,
                                             XKB_KEYMAP_COMPILE_NO_FLAGS
                                           )
                                         : nullptr;
  munmap(text, size);
  return keymap;
}

void keyboardKeymap(void*, wl_keyboard*, uint32_t format, int32_t fd, uint32_t size) {
  dropKeymap();
  xkb_keymap* keymap =
    format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 ? compileKeymap(fd, size) : nullptr;
  close(fd);
  if (!keymap) {
    std::cerr << "glim: the Wayland keymap did not compile; text keys and modifiers are off"
              << std::endl;
    return;
  }
  gKeyboard.keymap = keymap;
  gKeyboard.state = xkb_state_new(keymap);
}
void keyboardEnter(void*, wl_keyboard*, uint32_t serial, wl_surface* surface, wl_array*) {
  wayland().inputSerial = serial;
  gKeyboard.focus = surface;
}
void keyboardLeave(void*, wl_keyboard*, uint32_t, wl_surface* surface) {
  if (gKeyboard.focus == surface) gKeyboard.focus = nullptr;
}
void keyboardKey(void*, wl_keyboard*, uint32_t serial, uint32_t, uint32_t key, uint32_t state) {
  wayland().inputSerial = serial;
  Window* target = windowFromSurface(gKeyboard.focus);
  if (!target) return;
  const bool pressed = state == WL_KEYBOARD_KEY_STATE_PRESSED;
  if (pressed) {
    if (const std::optional<TextKeyChord> chord = textChord(key); chord && textKeyDown(*chord)) {
      return;
    }
  }
  Event e(pressed ? EventType::KeyDown : EventType::KeyUp);
  e.setKey(mapKey(key));
  target->dispatch(e);
}
void keyboardModifiers(
  void*,
  wl_keyboard*,
  uint32_t,
  uint32_t depressed,
  uint32_t latched,
  uint32_t locked,
  uint32_t group
) {
  if (gKeyboard.state)
    xkb_state_update_mask(gKeyboard.state, depressed, latched, locked, 0, 0, group);
}
void keyboardRepeatInfo(void*, wl_keyboard*, int32_t, int32_t) {}

// A keyboard the seat no longer has never sends again; the next one is new.
void releaseKeyboard() {
  if (!gKeyboard.keyboard) return;
  if (wl_keyboard_get_version(gKeyboard.keyboard) >= WL_KEYBOARD_RELEASE_SINCE_VERSION) {
    wl_keyboard_release(gKeyboard.keyboard);
  } else {
    wl_keyboard_destroy(gKeyboard.keyboard);
  }
  gKeyboard.keyboard = nullptr;
  gKeyboard.focus = nullptr;
  dropKeymap();
}

const wl_keyboard_listener kKeyboardListener = [] {
  wl_keyboard_listener l{};
  l.keymap = keyboardKeymap;
  l.enter = keyboardEnter;
  l.leave = keyboardLeave;
  l.key = keyboardKey;
  l.modifiers = keyboardModifiers;
  l.repeat_info = keyboardRepeatInfo;
  return l;
}();

}  // namespace

void keyboardCapability(wl_seat* seat, bool present) {
  if (present && !gKeyboard.keyboard) {
    gKeyboard.keyboard = wl_seat_get_keyboard(seat);
    wl_keyboard_add_listener(gKeyboard.keyboard, &kKeyboardListener, nullptr);
  } else if (!present && gKeyboard.keyboard) {
    releaseKeyboard();
  }
}

bool shiftHeld() { return modifierActive(XKB_MOD_NAME_SHIFT); }

void keyboardDisconnect() {
  releaseKeyboard();
  if (gKeyboard.context) xkb_context_unref(gKeyboard.context);
  gKeyboard = {};
}

}  // namespace glim::shell::detail
