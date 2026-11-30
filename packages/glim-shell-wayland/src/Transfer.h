#pragma once

#include <glim/shell/Clipboard.h>

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace glim::shell::detail {

// Text through a selection: the clipboard and the primary selection
// offer, pick and pipe text the same way.

// Text types in order of preference.
std::span<const char* const> textTypes();

// The preferred text type among those an offer lists, or null.
const char* textType(const std::vector<std::string>& offered);

// Reads what the owning client writes to the pipe receive is given,
// waiting at most a second on it.
ClipboardText receiveText(const std::function<void(int fd)>& receive);

// Writes text to a requesting client's fd and closes it.
void sendText(int fd, std::string_view text);

}  // namespace glim::shell::detail
