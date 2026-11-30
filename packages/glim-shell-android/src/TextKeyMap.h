#pragma once

#include <android/keycodes.h>
#include <glim/shell/TextKeys.h>

#include <cstdint>
#include <optional>

namespace glim::shell::detail {

// A TV remote's D-pad sends the arrow codes too; textKeyCommand decides
// whether the focused field takes them.
constexpr std::optional<TextKey> textKey(int32_t keyCode) {
  switch (keyCode) {
    case AKEYCODE_DPAD_LEFT:
      return TextKey::Left;
    case AKEYCODE_DPAD_RIGHT:
      return TextKey::Right;
    case AKEYCODE_DPAD_UP:
      return TextKey::Up;
    case AKEYCODE_DPAD_DOWN:
      return TextKey::Down;
    case AKEYCODE_MOVE_HOME:
      return TextKey::Home;
    case AKEYCODE_MOVE_END:
      return TextKey::End;
    case AKEYCODE_DEL:
      return TextKey::Backspace;
    case AKEYCODE_FORWARD_DEL:
      return TextKey::Delete;
    case AKEYCODE_INSERT:
      return TextKey::Insert;
    case AKEYCODE_A:
      return TextKey::A;
    case AKEYCODE_C:
      return TextKey::C;
    case AKEYCODE_V:
      return TextKey::V;
    case AKEYCODE_X:
      return TextKey::X;
    case AKEYCODE_Y:
      return TextKey::Y;
    case AKEYCODE_Z:
      return TextKey::Z;
    default:
      return std::nullopt;
  }
}

}  // namespace glim::shell::detail
