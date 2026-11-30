#pragma once

#include <glim/shell/TextKeys.h>
#include <xkbcommon/xkbcommon.h>

#include <optional>

namespace glim::shell::detail {

inline std::optional<TextKey> textKey(xkb_keysym_t sym) {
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

}  // namespace glim::shell::detail
