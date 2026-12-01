#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <typeinfo>
#include <vector>

#include "test_helpers.h"

// Text geometry gates: what record reports is what paint draws, and
// wrapping, alignment and truncation agree with the measured width.
// Checks today's code cannot pass are marked known and counted; a
// known check that stops failing fails the test, so the commit that
// fixes it must flip the mark.

namespace {

constexpr float kLine = Tokens::kTypeLine;

// Per-byte advances at kTypeLine; non-uniform, so a fixed-advance width
// cannot pass for a measured one.
float gAdvance[128];

float fakeMeasure(const char* s, float sizePx) {
  double w = 0.0;
  for (const char* p = s; *p; ++p) {
    const unsigned char c = static_cast<unsigned char>(*p);
    if (c < 128) w += static_cast<double>(gAdvance[c]) * (sizePx / kLine);
  }
  return static_cast<float>(w);
}

void seedAdvances(std::mt19937& rng) {
  std::uniform_real_distribution<float> adv(3.f, 15.f);
  for (float& a : gAdvance) a = adv(rng);
  gAdvance[static_cast<unsigned char>(' ')] = 4.f;
}

void classicAdvances() {
  const float fixed[] = {9.f, 6.f, 13.f, 7.f, 11.f, 4.f, 12.f, 8.f, 10.f, 5.f};
  for (int i = 0; i < 128; ++i) gAdvance[i] = fixed[i % 10];
  gAdvance[static_cast<unsigned char>(' ')] = 4.f;
}

Engine measuredEngine() {
  static Measurer m{&fakeMeasure};
  static Env node{&m, &typeid(Measurer), std::nullopt};
  return Engine{node, StoreRef{}};
}

// A theme type size over an engine; the scope must outlive its use.
struct Sized {
  ThemeScope scope;
  Env node;
  Engine engine;
  Sized(const Engine& base, float size) : engine(base) {
    scope.entries[0] = typeLine(size);
    scope.count = 1;
    node = Env{&scope, &typeid(ThemeScope), base.env};
    engine.env = node;
  }
  Sized(const Sized&) = delete;
};

struct Metric {
  bool measured;
  float width(const std::string& s, float size) const {
    if (measured) return fakeMeasure(s.c_str(), size);
    return static_cast<float>(s.size()) * Tokens::kTypeAdvance * size / kLine;
  }
};

struct Known {
  std::map<std::string, int> misses;
  std::map<std::string, int> checks;
  void check(const char* name, bool ok, bool known) {
    if (!known) {
      if (!ok) std::fprintf(stderr, "text geometry: %s failed\n", name);
      assert(ok);
      return;
    }
    ++checks[name];
    if (!ok) ++misses[name];
  }
  // Every known gap must still show; a fixed one is flipped, not kept.
  void expectGaps() const {
    for (const auto& [name, n] : checks) {
      const auto it = misses.find(name);
      const int miss = it == misses.end() ? 0 : it->second;
      std::printf("text geometry known gap %s: %d of %d\n", name.c_str(), miss, n);
      assert(miss > 0);
    }
  }
};

Block linesFor(const std::string& s, bool wrapped, int align) {
  if (wrapped) {
    if (align == kAlignCenter) return lines(s, wrap(), alignCenter());
    if (align == kAlignRight) return lines(s, wrap(), alignRight());
    return lines(s, wrap());
  }
  if (align == kAlignCenter) return lines(s, alignCenter());
  if (align == kAlignRight) return lines(s, alignRight());
  return lines(s);
}

std::vector<Rec::Entry> lineEntries(const Block& b, const Box& box, const Engine& e) {
  Rec rec;
  record(b, box, rec, e);
  std::vector<Rec::Entry> out;
  for (const auto& en : rec.entries)
    if (std::string(en.kind) == Lines::kKind) out.push_back(en);
  return out;
}

std::vector<Op> textOps(const Block& b, const Box& box, const Engine& e) {
  OpsRecorder rec;
  TestFeed feed;
  paintTree(b, box, e, rec, feed);
  std::vector<Op> out;
  for (const auto& o : rec.ops)
    if (o.kind == Op::Kind::Text) out.push_back(o);
  return out;
}

bool oneWord(const std::string& line) { return line.find(' ') == std::string::npos; }

void testRecordMatchesPaint(Known& known) {
  const std::string text = "Glim lays out text once and paints it where it said";
  const float widths[] = {kUnbounded, 180.f, 96.f, 40.f};
  const float sizes[] = {10.f, 14.f, 22.f};
  const int aligns[] = {kAlignLeft, kAlignCenter, kAlignRight};
  classicAdvances();
  for (bool measured : {false, true}) {
    const Metric metric{measured};
    for (float maxW : widths) {
      for (bool wrapped : {false, true}) {
        if (!wrapped && maxW != kUnbounded) continue;
        for (int align : aligns) {
          for (float size : sizes) {
            const Sized sized(measured ? measuredEngine() : Engine{}, size);
            const Engine& e = sized.engine;
            const Block b = linesFor(text, wrapped, align);
            const Box placed = e.place(b, {0, maxW, 0, kUnbounded});
            const float boxW = maxW == kUnbounded ? 480.f : maxW;
            const Box box{12.f, 30.f, boxW, kUnbounded};
            const auto entries = lineEntries(b, box, e);
            const auto ops = textOps(b, box, e);
            // Today's line metric: fixed advance at kTypeLine.
            const bool exact = !measured && size == kLine;
            assert(!entries.empty() && entries.size() == ops.size());
            float widest = 0.f;
            for (std::size_t i = 0; i < ops.size(); ++i) {
              const Rec::Entry& en = entries[i];
              assert(ops[i].text == en.text);
              assert(ops[i].box.x == en.box.x && ops[i].box.y == en.box.y);
              assert(ops[i].size == size);
              const float w = metric.width(en.text, size);
              widest = std::max(widest, w);
              float want = box.x;
              if (align == kAlignCenter) want += (box.w - w) * 0.5f;
              if (align == kAlignRight) want += box.w - w;
              known.check("aligned x", en.box.x == want, align != kAlignLeft && !exact);
              known.check("line advance", en.box.y == box.y + size * i, size != kLine);
              if (wrapped && maxW != kUnbounded) {
                known.check("wrap fits", w <= maxW + 0.001f || oneWord(en.text), !exact);
              }
            }
            known.check("placed width", placed.w == widest, wrapped ? !exact : size != kLine);
          }
        }
      }
    }
  }
}

// A field measures its caret at the size it paints.
void testFieldSize(Known& known) {
  classicAdvances();
  Store store;
  State<TextEdit> value = store.make<TextEdit>(TextEdit{.text = "hello", .selection = {0, 5}});
  for (float size : {14.f, 20.f}) {
    const Sized sized(measuredEngine(), size);
    const Engine& e = sized.engine;
    const Block b = textField({.value = value, .width = 200});
    const Box box{0, 0, 200, 40};
    OpsRecorder rec;
    TestFeed feed;
    paintTree(b, box, e, rec, feed);
    float lit = -1.f;
    for (const auto& o : rec.ops)
      if (o.kind == Op::Kind::Fill) lit = o.box.w;
    known.check("field width", lit == fakeMeasure("hello", size), size != kLine);
  }
}

std::vector<std::string> wrapped(const std::string& s, float maxW, float maxH, const Engine& e) {
  std::vector<std::string> out;
  for (const auto& en : lineEntries(lines(s, wrap()), {0, 0, maxW, maxH}, e))
    out.push_back(en.text);
  return out;
}

std::string withoutSpaces(const std::string& s) {
  std::string out;
  for (char c : s)
    if (c != ' ') out.push_back(c);
  return out;
}

std::vector<std::string> wordsOf(const std::string& s) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c != ' ') {
      cur.push_back(c);
    } else if (!cur.empty()) {
      out.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

std::string joined(const std::vector<std::string>& parts) {
  std::string out;
  for (const auto& p : parts) out += (out.empty() ? "" : " ") + p;
  return out;
}

// Seeded properties of the breaker, under the fixed and a measured metric.
void testWrapProperties(Known& known) {
  std::mt19937 rng(20261201u);
  std::uniform_int_distribution<int> len(0, 48);
  std::uniform_int_distribution<int> pick(0, 12);
  std::uniform_real_distribution<float> widthOf(6.f, 220.f);
  std::uniform_int_distribution<int> rows(0, 3);
  for (int n = 0; n < 2000; ++n) {
    const bool measured = n % 2 == 1;
    if (measured) seedAdvances(rng);
    const Metric metric{measured};
    const Engine e = measured ? measuredEngine() : Engine{};
    std::string s;
    const int count = len(rng);
    for (int i = 0; i < count; ++i) {
      const int k = pick(rng);
      s.push_back(k < 3 ? ' ' : static_cast<char>('a' + k));
    }
    const float maxW = widthOf(rng);
    const auto out = wrapped(s, maxW, kUnbounded, e);
    assert(!out.empty());
    assert(withoutSpaces(joined(out)) == withoutSpaces(s));
    for (const auto& line : out) {
      assert(line.empty() || (line.front() != ' ' && line.back() != ' '));
      assert(line.find("  ") == std::string::npos);
      known.check("fits", metric.width(line, kLine) <= maxW + 0.001f || line.size() <= 1, measured);
    }
    bool wordsFit = true;
    for (const auto& w : wordsOf(s)) wordsFit &= metric.width(w, kLine) <= maxW + 0.001f;
    if (wordsFit) known.check("round trip", joined(out) == joined(wordsOf(s)), measured);
    if (wordsFit) {
      for (std::size_t i = 0; i + 1 < out.size(); ++i) {
        const std::string next = out[i + 1].substr(0, out[i + 1].find(' '));
        known.check("greedy", metric.width(out[i] + " " + next, kLine) > maxW + 0.001f, measured);
      }
    }
    const auto wider = wrapped(s, maxW + 24.f, kUnbounded, e);
    assert(wider.size() <= out.size());
    const float maxH = kLine * static_cast<float>(rows(rng)) + 3.f;
    const auto cut = wrapped(s, maxW, maxH, e);
    const std::size_t cap = std::max<std::size_t>(1, static_cast<std::size_t>(maxH / kLine));
    assert(cut.size() <= cap);
    if (out.size() > cap) {
      const std::string& last = cut.back();
      assert(last.size() >= 3 || last == std::string(last.size(), '.'));
      assert(last.size() < 3 || last.substr(last.size() - 3) == "...");
      known.check("truncated fits", metric.width(last, kLine) <= maxW + 0.001f, measured);
    }
  }
}

}  // namespace

void test_text_geometry() {
  Known known;
  testRecordMatchesPaint(known);
  testFieldSize(known);
  testWrapProperties(known);
  known.expectGaps();
}
