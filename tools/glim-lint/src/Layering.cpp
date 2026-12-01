#include "Layering.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

#include "Tokenizer.h"

namespace glimlint {
namespace {

using Tokens = std::vector<Token>;
using Path = std::vector<std::string>;

constexpr std::array<std::string_view, 5> kSeamSuffixes{
  "Apple", "Metal", "Android", "Vulkan", "None"
};
constexpr std::array<std::string_view, 5> kPlatformMacros{
  "__APPLE__", "__ANDROID__", "__EMSCRIPTEN__", "__linux__", "_WIN32"
};
constexpr std::array<std::string_view, 6> kConditionals{
  "if", "ifdef", "ifndef", "elif", "elifdef", "elifndef"
};
constexpr std::array<std::string_view, 5> kSignatureTail{
  "const", "override", "final", "noexcept", "mutable"
};

template <std::size_t N>
bool oneOf(std::string_view s, const std::array<std::string_view, N>& set) {
  return std::find(set.begin(), set.end(), s) != set.end();
}

bool inToolkit(const Path& p) { return p.size() >= 2 && p[0] == "glim" && p[1] == "toolkit"; }

bool member(const Tokens& t, std::size_t i) {
  return i > 0 && (is(t[i - 1], ".") || is(t[i - 1], "->"));
}

Finding finding(std::string_view file, int line, std::string_view rule, std::string message) {
  return {std::string(file), line, std::move(message), std::string(rule)};
}

// Body of a `paint(...)` definition starting at `name`: [open, close) of
// its braces, or {0, 0} for a call or declaration.
std::pair<std::size_t, std::size_t> paintBody(const Tokens& t, std::size_t name) {
  if (member(t, name) || name + 1 >= t.size() || !is(t[name + 1], "(")) return {0, 0};
  std::size_t j = closeOf(t, name + 1, "(", ")") + 1;
  while (j < t.size() && oneOf(t[j].text, kSignatureTail)) ++j;
  if (j >= t.size() || !is(t[j], "{")) return {0, 0};
  return {j, closeOf(t, j, "{", "}")};
}

}  // namespace

std::vector<Finding> checkExampleLayering(std::string_view file, std::string_view src) {
  std::vector<Finding> findings;
  const Tokens t = tokenize(src);

  // One entry per open brace: the namespace names it adds (none for
  // non-namespace braces and anonymous namespaces).
  std::vector<Path> braces;
  auto current = [&] {
    Path p;
    for (const Path& b : braces) p.insert(p.end(), b.begin(), b.end());
    return p;
  };

  for (std::size_t i = 0; i < t.size(); ++i) {
    if (is(t[i], "namespace")) {
      Path names;
      std::size_t j = i + 1;
      for (; j < t.size() && (t[j].kind == Kind::Ident || is(t[j], "::")); ++j)
        if (t[j].kind == Kind::Ident) names.push_back(t[j].text);
      if (j >= t.size() || !is(t[j], "{")) continue;  // alias or using
      const Path before = current();
      Path after = before;
      after.insert(after.end(), names.begin(), names.end());
      if (!inToolkit(before) && inToolkit(after))
        findings.push_back(finding(
          file,
          t[i].line,
          kRuleToolkitNamespace,
          "reopens namespace glim::toolkit - use the app's own namespace"
        ));
      braces.push_back(std::move(names));
      i = j;
      continue;
    }
    if (is(t[i], "{")) {
      braces.emplace_back();
      continue;
    }
    if (is(t[i], "}")) {
      if (!braces.empty()) braces.pop_back();
      continue;
    }
    if (is(t[i], "detail")) {
      const bool qualified = i > 0 && is(t[i - 1], "::");
      const bool viaToolkit = qualified && i > 1 && is(t[i - 2], "toolkit");
      const bool unqualified =
        !qualified && i + 1 < t.size() && is(t[i + 1], "::") && inToolkit(current());
      if (viaToolkit || unqualified)
        findings.push_back(finding(
          file, t[i].line, kRuleToolkitDetail, "uses toolkit::detail - promote what it needs"
        ));
      continue;
    }
    if ((is(t[i], "pushGlass") || is(t[i], "pushShadow")) && member(t, i) && i + 1 < t.size() &&
        is(t[i + 1], "(")) {
      findings.push_back(finding(
        file,
        t[i].line,
        kRuleSinkPush,
        "calls sink." + t[i].text + " - use the glass()/shadow() tag"
      ));
      continue;
    }
    if (is(t[i], "paint")) {
      const auto [open, close] = paintBody(t, i);
      for (std::size_t k = open; k < close; ++k) {
        const bool formats = is(t[k], "snprintf") || is(t[k], "to_string");
        const bool reads = is(t[k], "store") && member(t, k);
        if (formats || reads)
          findings.push_back(finding(
            file,
            t[k].line,
            kRulePaintBody,
            "paint() " + std::string(formats ? "formats with " : "reads ") + t[k].text +
              " - pass it in as a prop"
          ));
      }
    }
  }
  return findings;
}

std::vector<Finding> checkPlatformMacros(std::string_view file, std::string_view src) {
  std::vector<Finding> findings;
  std::size_t pos = 0;
  int line = 1;
  while (pos < src.size()) {
    const int start = line;
    std::string text;
    // One logical line: join backslash continuations.
    while (pos < src.size()) {
      std::size_t end = src.find('\n', pos);
      if (end == std::string_view::npos) end = src.size();
      std::string_view part = src.substr(pos, end - pos);
      pos = end + 1;
      ++line;
      if (!part.empty() && part.back() == '\\') {
        text.append(part.substr(0, part.size() - 1));
        continue;
      }
      text.append(part);
      break;
    }
    const std::size_t hash = text.find_first_not_of(" \t");
    if (hash == std::string::npos || text[hash] != '#') continue;
    const std::size_t comment = text.find("//");
    if (comment != std::string::npos) text.resize(comment);

    std::vector<std::string> words;
    for (std::size_t k = hash + 1; k < text.size();) {
      const auto c = static_cast<unsigned char>(text[k]);
      if (!(std::isalnum(c) || c == '_')) {
        ++k;
        continue;
      }
      const std::size_t b = k;
      while (k < text.size() &&
             (std::isalnum(static_cast<unsigned char>(text[k])) || text[k] == '_'))
        ++k;
      words.push_back(text.substr(b, k - b));
    }
    if (words.empty() || !oneOf(words[0], kConditionals)) continue;
    for (std::size_t w = 1; w < words.size(); ++w)
      if (oneOf(words[w], kPlatformMacros) || words[w].starts_with("TARGET_OS_")) {
        findings.push_back(finding(
          file,
          start,
          kRulePlatformMacro,
          "#" + words[0] + " on " + words[w] +
            " - platform code belongs in a seam file or the shell"
        ));
        break;
      }
  }
  return findings;
}

bool isPlatformSeam(std::string_view file) {
  const std::size_t slash = file.find_last_of("/\\");
  std::string_view name = slash == std::string_view::npos ? file : file.substr(slash + 1);
  name = name.substr(0, name.find('.'));
  return std::any_of(kSeamSuffixes.begin(), kSeamSuffixes.end(), [&](std::string_view s) {
    return name.ends_with(s);
  });
}

}  // namespace glimlint
