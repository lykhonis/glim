#include "Transfer.h"

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <wayland-client.h>

#include "Display.h"

namespace glim::shell::detail {

namespace {

constexpr const char* kTextTypes[] = {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain"};
// How long a read waits for the owning client to write.
constexpr int kReadTimeoutMs = 1000;

}  // namespace

std::span<const char* const> textTypes() { return kTextTypes; }

const char* textType(const std::vector<std::string>& offered) {
  for (const char* want : kTextTypes) {
    for (const std::string& have : offered) {
      if (have == want) return want;
    }
  }
  return nullptr;
}

ClipboardText receiveText(const std::function<void(int fd)>& receive) {
  int fds[2];
  if (pipe2(fds, O_CLOEXEC) != 0) return {ClipboardStatus::Empty, {}};
  receive(fds[1]);
  close(fds[1]);
  wl_display_flush(wayland().display);
  std::string text;
  pollfd p{fds[0], POLLIN, 0};
  char buf[4096];
  while (poll(&p, 1, kReadTimeoutMs) > 0) {
    const ssize_t n = read(fds[0], buf, sizeof buf);
    if (n <= 0) break;
    text.append(buf, static_cast<std::size_t>(n));
  }
  close(fds[0]);
  return {text.empty() ? ClipboardStatus::Empty : ClipboardStatus::Ok, std::move(text)};
}

void sendText(int fd, std::string_view text) {
  for (std::size_t at = 0; at < text.size();) {
    const ssize_t n = write(fd, text.data() + at, text.size() - at);
    if (n <= 0) break;
    at += static_cast<std::size_t>(n);
  }
  close(fd);
}

}  // namespace glim::shell::detail
