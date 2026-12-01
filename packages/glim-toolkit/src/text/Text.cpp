#include "glim/toolkit/text/Text.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "glim/toolkit/Custom.h"
#include "glim/toolkit/Layout.h"
#include "glim/toolkit/Measure.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/Tags.h"
#include "glim/toolkit/Tokens.h"

namespace glim {
namespace toolkit {
namespace text {

namespace {

constexpr float kSlack = 0.001f;
constexpr std::string_view kDots = "...";

struct Metric {
  const Measurer* measurer;
  float size;
  float width(std::string_view s) const {
    if (measurer && measurer->measure) return measurer->measure(std::string(s).c_str(), size);
    return static_cast<float>(s.size()) * Tokens::kTypeAdvance * size / Tokens::kTypeLine;
  }
};

// The longest prefix of `s` no wider than maxW, at least `least` bytes.
std::size_t fitting(
  const Metric& m, std::string_view s, std::string_view tail, float maxW, std::size_t least
) {
  std::size_t n = least;
  while (n < s.size() && m.width(std::string(s.substr(0, n + 1)) + std::string(tail)) <= maxW) ++n;
  return n;
}

std::vector<std::string> words(std::string_view text) {
  std::vector<std::string> out;
  std::string cur;
  for (char ch : text) {
    if (ch != ' ') {
      cur.push_back(ch);
    } else if (!cur.empty()) {
      out.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

// Greedy: words join a line while it fits; a word wider than the line
// splits into the longest prefixes that fit.
std::vector<std::string> wrapped(const Metric& m, std::string_view text, float maxW) {
  if (isUnbounded(maxW)) return {std::string(text)};
  const std::vector<std::string> all = words(text);
  if (all.empty()) return {""};
  std::vector<std::string> lines;
  std::string line;
  auto flush = [&](const std::string& w) {
    if (line.empty()) {
      line = w;
    } else if (m.width(line + ' ' + w) <= maxW + kSlack) {
      line += ' ';
      line += w;
    } else {
      lines.push_back(line);
      line = w;
    }
  };
  for (const auto& w : all) {
    if (m.width(w) <= maxW + kSlack) {
      flush(w);
      continue;
    }
    std::string_view rest = w;
    while (!rest.empty()) {
      const std::size_t n = fitting(m, rest, {}, maxW, 1);
      flush(std::string(rest.substr(0, n)));
      rest.remove_prefix(n);
    }
  }
  if (!line.empty()) lines.push_back(line);
  if (lines.empty()) lines.push_back("");
  return lines;
}

// Keeps the lines that fit maxH; the last kept line ends in dots.
void truncated(const Metric& m, std::vector<std::string>& lines, float maxW, float maxH) {
  if (isUnbounded(maxH)) return;
  const int fit = std::max(1, static_cast<int>(maxH / m.size));
  if (static_cast<int>(lines.size()) <= fit) return;
  lines.resize(static_cast<std::size_t>(fit));
  std::string& last = lines.back();
  if (m.width(last + std::string(kDots)) <= maxW + kSlack) {
    last += kDots;
    return;
  }
  if (m.width(kDots) <= maxW) {
    last = last.substr(0, fitting(m, last, kDots, maxW, 0)) + std::string(kDots);
    return;
  }
  last = std::string(kDots.substr(0, fitting(m, kDots, {}, maxW, 0)));
}

}  // namespace

Laid layout(const Request& r, const Engine& e) {
  const auto measurer = e.get<Measurer>();
  const Metric m{measurer ? &measurer->get() : nullptr, r.style.size};
  std::vector<std::string> lines =
    r.wrap ? wrapped(m, r.text, r.box.w) : std::vector<std::string>{std::string(r.text)};
  truncated(m, lines, r.box.w, r.box.h);
  Laid out;
  out.bounds = {r.box.x, r.box.y, 0, 0};
  for (std::size_t i = 0; i < lines.size(); ++i) {
    const float w = m.width(lines[i]);
    float x = r.box.x;
    if (r.align == kAlignCenter) x += (r.box.w - w) * 0.5f;
    if (r.align == kAlignRight) x += r.box.w - w;
    out.lines.push_back(
      {{x, r.box.y + static_cast<float>(i) * m.size, w, m.size}, std::move(lines[i])}
    );
    out.bounds.w = std::max(out.bounds.w, w);
  }
  out.bounds.h = static_cast<float>(out.lines.size()) * m.size;
  return out;
}

void draw(const Laid& laid, AnySink& sink, std::uint32_t ink, float size) {
  for (const auto& l : laid.lines) sink.text(l.box.x, l.box.y, l.text, ink, size);
}

}  // namespace text
}  // namespace toolkit
}  // namespace glim
