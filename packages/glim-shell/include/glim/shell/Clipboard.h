#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace glim::shell {

// The system clipboard's text. Every shell defines these; a shell without
// clipboard access answers Unsupported, never a silent empty read or a
// dropped write. Main thread only.
enum class ClipboardStatus { Ok, Empty, Unsupported };

// Primary is the selection a middle click pastes, where the platform has
// one (Wayland); elsewhere it reads Unsupported.
enum class ClipboardSource : std::uint8_t { Clipboard, Primary };

struct ClipboardText {
  ClipboardStatus status = ClipboardStatus::Unsupported;
  std::string text;
};

ClipboardText readClipboard(ClipboardSource source = ClipboardSource::Clipboard);
ClipboardStatus writeClipboard(std::string_view text);

}  // namespace glim::shell
