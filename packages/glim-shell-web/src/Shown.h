#pragma once

#include <glim/shell/TextKeys.h>

#include <string>
#include <vector>

namespace glim::shell {

class Window;

namespace detail {

// Shown windows, in show order; the main loop sends each a frame.
std::vector<Window*>& shownWindows();

// Sends the canvas's pointer events and the page's keys to the window.
void listen(Window* window, const std::string& selector);
// Whether the text bridge holds focus and its field takes the key.
bool textInputTakes(TextKey key);

}  // namespace detail
}  // namespace glim::shell
