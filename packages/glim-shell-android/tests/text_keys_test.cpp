#include "TextKeyMap.h"

// Compiled with the shell: Android has no host test runner, so the key map
// is checked at compile time.
namespace {

using glim::shell::TextKey;
using glim::shell::detail::textKey;

static_assert(textKey(AKEYCODE_DPAD_UP) == TextKey::Up);
static_assert(textKey(AKEYCODE_DPAD_DOWN) == TextKey::Down);
static_assert(textKey(AKEYCODE_DPAD_LEFT) == TextKey::Left);
static_assert(textKey(AKEYCODE_DPAD_RIGHT) == TextKey::Right);
static_assert(textKey(AKEYCODE_MOVE_HOME) == TextKey::Home);
static_assert(textKey(AKEYCODE_MOVE_END) == TextKey::End);
static_assert(textKey(AKEYCODE_DEL) == TextKey::Backspace);
static_assert(textKey(AKEYCODE_FORWARD_DEL) == TextKey::Delete);
static_assert(textKey(AKEYCODE_INSERT) == TextKey::Insert);
static_assert(textKey(AKEYCODE_A) == TextKey::A);
static_assert(textKey(AKEYCODE_Z) == TextKey::Z);
static_assert(!textKey(AKEYCODE_DPAD_CENTER));
static_assert(!textKey(AKEYCODE_ENTER));
static_assert(!textKey(AKEYCODE_B));

}  // namespace
