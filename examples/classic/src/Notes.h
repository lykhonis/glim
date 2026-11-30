#pragma once

// The Notes window's rules as plain values: what a note holds and the
// status line under it.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace glim::classic {

struct Note {
  std::string title;
  std::string body;
  bool operator==(const Note&) const = default;
};

std::size_t wordCount(std::string_view text);

// "New note" before anything is typed, then the body's word count,
// marked saved while the note matches what Save last kept.
std::string noteStatus(
  const Note& now, const std::optional<Note>& saved
);

}  // namespace glim::classic
