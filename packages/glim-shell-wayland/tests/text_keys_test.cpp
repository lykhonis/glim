#include <cassert>
#include <cstdio>
#include <optional>

#include "TextKeyMap.h"

int main() {
  using glim::shell::TextKey;
  using glim::shell::detail::textKey;
  struct Mapped {
    xkb_keysym_t sym;
    TextKey key;
  };
  const Mapped mapped[] = {
    {XKB_KEY_Up, TextKey::Up},
    {XKB_KEY_KP_Up, TextKey::Up},
    {XKB_KEY_Down, TextKey::Down},
    {XKB_KEY_KP_Down, TextKey::Down},
    {XKB_KEY_Left, TextKey::Left},
    {XKB_KEY_KP_Right, TextKey::Right},
    {XKB_KEY_Home, TextKey::Home},
    {XKB_KEY_KP_End, TextKey::End},
    {XKB_KEY_BackSpace, TextKey::Backspace},
    {XKB_KEY_KP_Delete, TextKey::Delete},
    {XKB_KEY_Insert, TextKey::Insert},
    {XKB_KEY_A, TextKey::A},
    {XKB_KEY_z, TextKey::Z},
  };
  for (const Mapped& m : mapped) assert(textKey(m.sym) == m.key);
  assert(!textKey(XKB_KEY_Return) && !textKey(XKB_KEY_b));
  // Up and Down reach the one rule: a single-line field leaves them to focus.
  for (const xkb_keysym_t sym : {XKB_KEY_Up, XKB_KEY_Down}) {
    const std::optional<TextKey> key = textKey(sym);
    assert(key && !glim::shell::textKeyCommand({.key = *key}, false));
    assert(glim::shell::textKeyCommand({.key = *key}, true));
  }
  std::puts("wayland text keys ok");
  return 0;
}
