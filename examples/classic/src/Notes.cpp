#include "Notes.h"

namespace glim::classic {

std::size_t wordCount(std::string_view text) {
  std::size_t words = 0;
  bool inWord = false;
  for (const char c : text) {
    const bool space = c == ' ' || c == '\t' || c == '\n' || c == '\r';
    if (!space && !inWord) ++words;
    inWord = !space;
  }
  return words;
}

std::string noteStatus(
  const Note& now, const std::optional<Note>& saved
) {
  if (now == Note{} && !saved) return "New note";
  const std::size_t n = wordCount(now.body);
  const std::string words =
    std::to_string(n) + (n == 1 ? " word" : " words");
  return saved && *saved == now ? "Saved, " + words : words;
}

}  // namespace glim::classic
