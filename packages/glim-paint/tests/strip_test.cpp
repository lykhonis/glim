// Row-banded solid polyline and rounded-stroke flattens match a
// brute-force per-pixel scan.

#include "Strip.h"
#include "StripRows.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <vector>

namespace {

using glim::Vec2;
using glim::paint::Strip;

float coverageAt(const std::vector<Strip>& strips, int x, int y) {
  for (const Strip& s : strips) {
    if (static_cast<float>(y) < s.y || static_cast<float>(y) >= s.y + s.height) continue;
    for (const auto& sp : s.spans)
      if (static_cast<float>(x) >= sp.x0 && static_cast<float>(x) < sp.x1) return sp.coverage;
  }
  return 0.f;
}

std::uint32_t lcg(std::uint32_t& state) {
  state = state * 1664525u + 1013904223u;
  return state >> 8;
}

constexpr int kTargetW = 64;
constexpr int kTargetH = 48;

// Alpha each target pixel receives from the quads, by overlap area.
std::vector<float> painted(const std::vector<glim::paint::Quad>& quads) {
  std::vector<float> grid(static_cast<std::size_t>(kTargetW * kTargetH), 0.f);
  for (const glim::paint::Quad& q : quads) {
    const int x0 = std::max(0, static_cast<int>(std::floor(q.x)));
    const int y0 = std::max(0, static_cast<int>(std::floor(q.y)));
    const int x1 = std::min(kTargetW, static_cast<int>(std::ceil(q.x + q.w)));
    const int y1 = std::min(kTargetH, static_cast<int>(std::ceil(q.y + q.h)));
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x) {
        const float fx = static_cast<float>(x), fy = static_cast<float>(y);
        const float ox = std::min(fx + 1.f, q.x + q.w) - std::max(fx, q.x);
        const float oy = std::min(fy + 1.f, q.y + q.h) - std::max(fy, q.y);
        grid[static_cast<std::size_t>(y * kTargetW + x)] += ox * oy * q.a;
      }
  }
  return grid;
}

std::vector<glim::paint::Quad> flattenWorld(
  const glim::paint::Shape& shape,
  const glim::Mat4& world,
  const glim::paint::ClipState& clip,
  const std::optional<glim::Rect>& target
) {
  std::vector<glim::paint::Quad> quads;
  std::vector<glim::paint::BlitQuad> blits;
  std::vector<glim::paint::GradientQuad> gradients;
  glim::paint::appendShapeWorld(quads, blits, gradients, shape, world, clip, target);
  return quads;
}

glim::Mat4 turnAbout(float cx, float cy, float radians) {
  return glim::Mat4::translate(cx, cy) * glim::Mat4::rotateZ(radians) *
         glim::Mat4::translate(-cx, -cy);
}

// A rotated band twice the target's width samples coverage only inside
// the target, and draws only there.
int checkRotatedCull() {
  using namespace glim::paint;
  const glim::Rect target{{0, 0}, {kTargetW, kTargetH}};
  const glim::Rect band{{-kTargetW / 2.f, kTargetH / 2.f - 4.f}, {kTargetW * 2.f, 8.f}};
  const glim::Mat4 world = turnAbout(kTargetW / 2.f, kTargetH / 2.f, 0.35f);
  const PixelBounds sampled = coverageSamples(transformRect(world, band), ClipState{}, target);
  const long samples = static_cast<long>(sampled.x1 - sampled.x0) * (sampled.y1 - sampled.y0);
  int failures = 0;
  if (samples > static_cast<long>(kTargetW) * kTargetH) {
    std::cerr << "rotated band samples " << samples << " pixels, target holds "
              << kTargetW * kTargetH << "\n";
    ++failures;
  }
  const FillRect fill{band, Matter::solid(glim::Color{255, 255, 255, 255})};
  for (const Quad& q : flattenWorld(fill, world, ClipState{}, target))
    if (q.x < 0.f || q.y < 0.f || q.x + q.w > kTargetW || q.y + q.h > kTargetH) {
      std::cerr << "rotated band draws outside the target at " << q.x << "," << q.y << "\n";
      ++failures;
      break;
    }
  return failures;
}

// Culling to clip and target never changes a visible pixel: every shape
// kind, at random turns, under no clip, a sharp clip or a rounded clip.
int checkCullKeepsPixels() {
  using namespace glim::paint;
  std::uint32_t seed = 11;
  auto pick = [&](int lo, int hi) {
    return static_cast<float>(lo) +
           static_cast<float>(lcg(seed) % static_cast<std::uint32_t>((hi - lo) * 10)) / 10.f;
  };
  const Matter white = Matter::solid(glim::Color{255, 255, 255, 255});
  const glim::Rect target{{0, 0}, {kTargetW, kTargetH}};
  int failures = 0;
  for (int c = 0; c < 600; ++c) {
    const glim::Rect rect{{pick(-60, 60), pick(-60, 40)}, {pick(4, 160), pick(4, 120)}};
    Shape shape = FillRect{rect, white};
    switch (c % 5) {
      case 1:
        shape = FillRounded{rect, glim::Radius{pick(0, 20)}, white};
        break;
      case 2:
        shape = Stroke{rect, glim::Radius{pick(0, 12)}, pick(1, 6), white};
        break;
      case 3:
        shape = Arc{
          {pick(-20, 80), pick(-20, 60)},
          pick(8, 60),
          pick(1, 8),
          pick(0, 360),
          pick(30, 360),
          white
        };
        break;
      case 4:
        shape = Polyline{
          {{pick(-60, 120), pick(-60, 100)},
           {pick(-60, 120), pick(-60, 100)},
           {pick(-60, 120), pick(-60, 100)}},
          pick(1, 5),
          0.f,
          white
        };
        break;
      default:
        break;
    }
    ClipState clip;
    if (c % 3 != 0) {
      clip.active = true;
      clip.rect = {{pick(-10, 30), pick(-10, 20)}, {pick(10, 70), pick(10, 60)}};
      if (c % 3 == 2) clip.radius = glim::Radius{pick(0, 10)};
    }
    const glim::Mat4 world = turnAbout(pick(0, kTargetW), pick(0, kTargetH), pick(0, 6));
    const std::vector<float> want = painted(flattenWorld(shape, world, clip, std::nullopt));
    const std::vector<float> got = painted(flattenWorld(shape, world, clip, target));
    for (std::size_t i = 0; i < want.size(); ++i)
      if (std::fabs(want[i] - got[i]) > 1e-5f) {
        std::cerr << "cull case " << c << " pixel " << i % kTargetW << "," << i / kTargetW
                  << " got " << got[i] << " want " << want[i] << "\n";
        ++failures;
        break;
      }
  }
  return failures;
}

// A clip cuts in both axes: no shape kind, straight or turned, paints a
// pixel wholly outside a sharp or rounded clip.
int checkClipCutsBothAxes() {
  using namespace glim::paint;
  std::uint32_t seed = 5;
  auto pick = [&](int lo, int hi) {
    return static_cast<float>(lo) +
           static_cast<float>(lcg(seed) % static_cast<std::uint32_t>((hi - lo) * 10)) / 10.f;
  };
  const Matter white = Matter::solid(glim::Color{255, 255, 255, 255});
  int failures = 0;
  for (int c = 0; c < 300; ++c) {
    const glim::Rect rect{{pick(-20, 30), pick(-20, 20)}, {pick(10, 90), pick(10, 70)}};
    Shape shape = FillRect{rect, white};
    if (c % 3 == 1) shape = FillRounded{rect, glim::Radius{pick(0, 10)}, white};
    if (c % 3 == 2) shape = Stroke{rect, glim::Radius{pick(0, 8)}, pick(1, 6), white};
    ClipState clip;
    clip.active = true;
    clip.rect = {{pick(0, 30), pick(0, 20)}, {pick(4, 30), pick(4, 24)}};
    if (c % 2) clip.radius = glim::Radius{pick(0, 4)};
    const glim::Mat4 world = c % 4 == 3
                               ? turnAbout(pick(0, kTargetW), pick(0, kTargetH), pick(0, 6))
                               : glim::Mat4::identity();
    const std::vector<float> got = painted(flattenWorld(shape, world, clip, std::nullopt));
    for (int y = 0; y < kTargetH; ++y)
      for (int x = 0; x < kTargetW; ++x) {
        const float fx = static_cast<float>(x), fy = static_cast<float>(y);
        const bool outside =
          fx + 1.f <= clip.rect.origin.x || fx >= clip.rect.origin.x + clip.rect.size.x ||
          fy + 1.f <= clip.rect.origin.y || fy >= clip.rect.origin.y + clip.rect.size.y;
        if (!outside || got[static_cast<std::size_t>(y * kTargetW + x)] <= 1e-5f) continue;
        std::cerr << "clip case " << c << " paints " << x << "," << y << " outside the clip\n";
        ++failures;
        y = kTargetH;
        break;
      }
  }
  return failures;
}

// A rounded rect paints each pixel once, with the coverage every renderer
// shares (roundedCoverage), and its area: uniform, asymmetric, one-sided,
// pill and fractional radii on fractional rects.
int checkRoundedPaintsOnce() {
  using namespace glim::paint;
  std::uint32_t seed = 23;
  auto pick = [&](float lo, float hi) {
    return lo + (hi - lo) * static_cast<float>(lcg(seed) % 10000) / 10000.f;
  };
  int failures = 0;
  for (int c = 0; c < 600; ++c) {
    const glim::Rect rect{{pick(1, 9), pick(1, 7)}, {pick(0.5f, 52), pick(0.5f, 38)}};
    const float shortSide = std::min(rect.size.x, rect.size.y);
    glim::Radius radius;
    switch (c % 5) {
      case 0:
        radius = glim::Radius{pick(0, shortSide * 0.5f)};
        break;
      case 1:
        radius = {pick(0, 20), pick(0, 20), pick(0, 20), pick(0, 20)};
        break;
      case 2:
        radius = c % 2 ? glim::Radius{pick(1, 30), 0.f, pick(1, 30), 0.f}
                       : glim::Radius{pick(1, 30), pick(1, 30), 0.f, 0.f};
        break;
      case 3:
        radius = glim::Radius{c % 2 ? shortSide * 0.5f : 999.f};
        break;
      default:
        radius = {pick(0, 3), pick(0, 3), pick(0, 3), pick(0, 3)};
        break;
    }
    std::vector<Strip> strips;
    flattenRounded(rect, radius, strips);
    std::vector<Quad> quads;
    stripsToQuads(strips, glim::Vec4{1.f, 1.f, 1.f, 1.f}, quads);
    const std::vector<float> got = painted(quads);
    const glim::Radius r = clampRadius(rect, radius);
    float sum = 0.f;
    bool reported = false;
    for (int y = 0; y < kTargetH; ++y)
      for (int x = 0; x < kTargetW; ++x) {
        const float a = got[static_cast<std::size_t>(y * kTargetW + x)];
        sum += a;
        const float want =
          roundedCoverage(rect, r, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
        const bool twice = a > 1.f + 1e-4f;
        if (!reported && (twice || (!sharp(r) && std::fabs(a - want) > 1.5f / 255.f))) {
          reported = true;
          if (++failures < 8)
            std::cerr << "rounded case " << c << " pixel " << x << "," << y << " paints " << a
                      << ", coverage " << want << "\n";
        }
      }
    const float corners = r.lt * r.lt + r.rt * r.rt + r.lb * r.lb + r.rb * r.rb;
    // The coverage ramp is an area only where opposite edges sit a few
    // pixels apart, and the formula below only where corners leave the
    // sides straight.
    const bool measurable =
      shortSide >= 4.f && std::max({r.lt, r.rt, r.lb, r.rb}) <= shortSide * 0.5f + 1e-4f;
    const float area = rect.size.x * rect.size.y - (1.f - 3.14159265f / 4.f) * corners;
    const float tolerance = 0.02f * (rect.size.x + rect.size.y) + 0.05f;
    if (measurable && std::fabs(sum - area) > tolerance && ++failures < 8)
      std::cerr << "rounded case " << c << " paints area " << sum << ", want " << area << "\n";
  }
  if (failures) std::cerr << failures << " rounded cases fail\n";
  return failures;
}

}  // namespace

int main() {
  std::uint32_t seed = 7;
  int failures = 0;
  for (int c = 0; c < 24; ++c) {
    const std::size_t n = 2 + lcg(seed) % 7;
    std::vector<Vec2> pts;
    for (std::size_t i = 0; i < n; ++i)
      pts.push_back(
        {static_cast<float>(lcg(seed) % 2000) / 10.f, static_cast<float>(lcg(seed) % 1200) / 10.f}
      );
    const float width = 0.6f + static_cast<float>(lcg(seed) % 40) / 10.f;
    std::vector<Strip> strips;
    glim::paint::flattenSolidPolyline(pts.data(), pts.size(), width, strips);
    for (int y = -8; y < 132; ++y)
      for (int x = -8; x < 212; ++x) {
        float want = glim::paint::polylineCoverage(
          pts.data(),
          pts.size(),
          width,
          0.f,
          static_cast<float>(x) + 0.5f,
          static_cast<float>(y) + 0.5f
        );
        const float got = coverageAt(strips, x, y);
        if (got != glim::paint::snapCoverage(want) && ++failures < 5)
          std::cerr << "case " << c << " px " << x << "," << y << " got " << got << " want " << want
                    << "\n";
      }
  }
  // Rounded strokes: banded rows skip the hole, the coverage stays the
  // outer-minus-inner difference everywhere.
  for (int c = 0; c < 40; ++c) {
    using glim::Radius;
    using glim::Rect;
    const Rect rect{
      {static_cast<float>(lcg(seed) % 400) / 10.f, static_cast<float>(lcg(seed) % 400) / 10.f},
      {static_cast<float>(lcg(seed) % 1600) / 10.f, static_cast<float>(lcg(seed) % 900) / 10.f}
    };
    auto pick = [&] { return static_cast<float>(lcg(seed) % 300) / 10.f; };
    const Radius radius = c % 2 ? Radius{pick()} : Radius{pick(), pick(), pick(), pick()};
    const float width = 0.5f + static_cast<float>(lcg(seed) % 40) / 10.f;
    std::vector<Strip> strips;
    glim::paint::flattenStroke(rect, radius, width, strips);
    const float h = width * 0.5f;
    const Rect outer{
      {rect.origin.x - h, rect.origin.y - h}, {rect.size.x + width, rect.size.y + width}
    };
    const Rect inner{
      {rect.origin.x + h, rect.origin.y + h}, {rect.size.x - width, rect.size.y - width}
    };
    const Radius orad{radius.lt + h, radius.rt + h, radius.lb + h, radius.rb + h};
    const Radius irad{
      std::max(0.f, radius.lt - h),
      std::max(0.f, radius.rt - h),
      std::max(0.f, radius.lb - h),
      std::max(0.f, radius.rb - h)
    };
    for (int y = -8; y < 152; ++y)
      for (int x = -8; x < 212; ++x) {
        const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
        float want = glim::paint::roundedCoverage(outer, orad, px, py);
        if (inner.size.x > 1e-4f && inner.size.y > 1e-4f)
          want = std::max(0.f, want - glim::paint::roundedCoverage(inner, irad, px, py));
        const float got = coverageAt(strips, x, y);
        if (got != glim::paint::snapCoverage(want) && ++failures < 5)
          std::cerr << "stroke case " << c << " px " << x << "," << y << " got " << got << " want "
                    << want << "\n";
      }
  }
  if (failures) {
    std::cerr << failures << " pixel mismatches\n";
    return EXIT_FAILURE;
  }
  // Polyline memo: a cache hit returns exactly what flattening produced.
  {
    using namespace glim::paint;
    Polyline line;
    line.points = {{2, 3}, {40, 17}, {9, 30}};
    line.width = 3.f;
    std::vector<Strip> direct, first, second;
    flattenSolidPolyline(line.points.data(), line.points.size(), line.width, direct);
    flattenPolyline(line, first);
    flattenPolyline(line, second);
    const auto same = [](const std::vector<Strip>& a, const std::vector<Strip>& b) {
      if (a.size() != b.size()) return false;
      for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].y != b[i].y || a[i].height != b[i].height ||
            a[i].spans.size() != b[i].spans.size())
          return false;
        for (std::size_t k = 0; k < a[i].spans.size(); ++k) {
          const StripSpan &x = a[i].spans[k], &y = b[i].spans[k];
          if (x.x0 != y.x0 || x.x1 != y.x1 || x.coverage != y.coverage) return false;
        }
      }
      return true;
    };
    if (direct.empty() || !same(direct, first) || !same(direct, second)) {
      std::cerr << "polyline cache differs from direct flatten\n";
      return EXIT_FAILURE;
    }
  }
  if (checkRotatedCull() + checkCullKeepsPixels() + checkClipCutsBothAxes() +
        checkRoundedPaintsOnce() >
      0)
    return EXIT_FAILURE;
  std::cout << "strip_test ok\n";
  return EXIT_SUCCESS;
}
