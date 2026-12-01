#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace glimlint {

enum class Kind { Ident, Punct, Literal };

struct Token {
  Kind kind;
  std::string text;
  int line;
};

// Forgiving C++ tokenizer: drops comments and preprocessor lines,
// collapses string/char/number literals, keeps `->` and `::` whole.
std::vector<Token> tokenize(std::string_view src);

inline bool is(const Token& t, std::string_view text) { return t.text == text; }

// Index of the token closing the bracket opened at `open`, or size.
std::size_t closeOf(
  const std::vector<Token>& t, std::size_t open, std::string_view o, std::string_view c
);

}  // namespace glimlint
