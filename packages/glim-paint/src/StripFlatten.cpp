#include <glim/paint/ColorSpace.h>

#include <algorithm>
#include <cmath>

#include "Strip.h"
#include "StripRows.h"

namespace glim::paint {
namespace {

inline float discCoverage(float cx, float cy, float r, float px, float py) {
  const float aa = 0.5f - (std::hypot(px - cx, py - cy) - r);
  if (aa <= 0.f) return 0.f;
  if (aa >= 1.f) return 1.f;
  return aa;
}

}  // namespace

void flattenDottedPolyline(
  const Vec2* pts, std::size_t n, float width, float dotPitch, std::vector<Strip>& out
) {
  if (n < 2 || width <= 0.f || dotPitch <= 0.f) return;
  out.reserve(out.size() + n * 4);
  const float r = width * 0.5f;
  float acc = 0.f;
  for (std::size_t i = 0; i + 1 < n; ++i) {
    const float abx = pts[i + 1].x - pts[i].x, aby = pts[i + 1].y - pts[i].y;
    const float segLen = std::hypot(abx, aby);
    if (segLen <= 1e-9f) continue;
    const float startOff = std::ceil(acc / dotPitch) * dotPitch - acc;
    for (float d = startOff; d <= segLen; d += dotPitch) {
      const float t = d / segLen;
      const float cx = pts[i].x + abx * t, cy = pts[i].y + aby * t;
      const int x0 = static_cast<int>(std::floor(cx - r)) - 1;
      const int y0 = static_cast<int>(std::floor(cy - r)) - 1;
      const int x1 = static_cast<int>(std::ceil(cx + r)) + 1;
      const int y1 = static_cast<int>(std::ceil(cy + r)) + 1;
      flattenCoverage(x0, y0, x1, y1, out, [&](float px, float py) {
        return discCoverage(cx, cy, r, px, py);
      });
    }
    acc += segLen;
  }
  packHeight1(out);
}

// Solid polyline, row-banded: a segment only covers pixels within half+0.5 of it,
// so each row evaluates only segments whose padded y-range holds the row, over
// their padded x-intervals. Skipped pixels have zero coverage; spans match a full
// bbox scan of polylineCoverage exactly.
void flattenSolidPolyline(const Vec2* pts, std::size_t n, float width, std::vector<Strip>& out) {
  if (n < 2 || width <= 0.f) return;
  const float half = width * 0.5f, pad = half + 1.f;
  float top = pts[0].y, bottom = pts[0].y;
  for (std::size_t i = 1; i < n; ++i)
    top = std::min(top, pts[i].y), bottom = std::max(bottom, pts[i].y);
  const int y0 = static_cast<int>(std::floor(top - pad));
  const int y1 = static_cast<int>(std::ceil(bottom + pad));
  struct Reach {
    std::size_t segment;
    int lo, hi;
  };
  std::vector<Reach> active;
  std::vector<std::pair<int, int>> spans;
  for (int y = y0; y < y1; ++y) {
    const float cy = static_cast<float>(y) + 0.5f;
    active.clear();
    spans.clear();
    for (std::size_t i = 0; i + 1 < n; ++i) {
      const Vec2 a = pts[i], b = pts[i + 1];
      if (cy < std::min(a.y, b.y) - pad || cy > std::max(a.y, b.y) + pad) continue;
      float t0 = 0.f, t1 = 1.f;
      const float dy = b.y - a.y;
      if (std::fabs(dy) > 1e-6f) {
        const float ta = (cy - pad - a.y) / dy, tb = (cy + pad - a.y) / dy;
        t0 = std::max(0.f, std::min(ta, tb));
        t1 = std::min(1.f, std::max(ta, tb));
      }
      const float xa = a.x + (b.x - a.x) * t0, xb = a.x + (b.x - a.x) * t1;
      const int lo = static_cast<int>(std::floor(std::min(xa, xb) - pad - 1.f));
      const int hi = static_cast<int>(std::ceil(std::max(xa, xb) + pad + 1.f));
      active.push_back({i, lo, hi});
      spans.emplace_back(
        static_cast<int>(std::floor(std::min(a.x, b.x) - pad)),
        static_cast<int>(std::ceil(std::max(a.x, b.x) + pad))
      );
    }
    if (active.empty()) continue;
    std::sort(spans.begin(), spans.end());
    Strip s;
    s.y = static_cast<float>(y);
    s.height = 1.f;
    std::size_t k = 0;
    while (k < spans.size()) {
      int lo = spans[k].first, hi = spans[k].second;
      for (++k; k < spans.size() && spans[k].first <= hi; ++k) hi = std::max(hi, spans[k].second);
      int runX = lo;
      float runCov = 0.f;
      for (int x = lo; x <= hi; ++x) {
        float cov = 0.f;
        if (x < hi) {
          float best = 1e9f;
          const Vec2 p{static_cast<float>(x) + 0.5f, cy};
          for (const Reach& r : active) {
            if (x < r.lo || x > r.hi) continue;
            float t = 0.f, len = 0.f;
            best = std::min(best, segDist(p, pts[r.segment], pts[r.segment + 1], t, len));
          }
          cov = snapCoverage(std::clamp(0.5f - (best - half), 0.f, 1.f));
        }
        if (x == lo) {
          runCov = cov;
          continue;
        }
        if (x < hi && sameCoverage(cov, runCov)) continue;
        if (runCov > 0.f) addSpan(s, static_cast<float>(runX), static_cast<float>(x), runCov);
        runX = x;
        runCov = cov;
      }
    }
    if (!s.spans.empty()) out.push_back(std::move(s));
  }
  packHeight1(out);
}

void flattenRounded(const Rect& rect, Radius radius, std::vector<Strip>& out) {
  if (rect.size.x <= 0.f || rect.size.y <= 0.f) {
    return;
  }
  radius = clampRadius(rect, radius);
  const auto emitRect = [&](Rect r) {
    if (r.size.x <= 0.f || r.size.y <= 0.f) {
      return;
    }
    Strip s;
    s.y = r.origin.y;
    s.height = r.size.y;
    addSpan(s, r.origin.x, r.origin.x + r.size.x, 1.f);
    out.push_back(std::move(s));
  };
  if (sharp(radius)) {
    emitRect(rect);
    return;
  }
  // One pass over pixel rows, each pixel sampled once. Past the widest
  // corner on each side a row's coverage is constant, and rows between
  // the corners repeat, so those collapse to one span and one strip.
  const float x0 = rect.origin.x;
  const float x1 = rect.origin.x + rect.size.x;
  const float y0 = rect.origin.y;
  const float y1 = rect.origin.y + rect.size.y;
  const int px0 = static_cast<int>(std::floor(x0));
  const int px1 = static_cast<int>(std::ceil(x1));
  const int left =
    std::min(px1, static_cast<int>(std::ceil(x0 + std::max(radius.lt, radius.lb))) + 1);
  const int right =
    std::max(left, static_cast<int>(std::floor(x1 - std::max(radius.rt, radius.rb))) - 1);
  const int bandTop = static_cast<int>(std::ceil(y0 + std::max(radius.lt, radius.rt)));
  const int bandBottom = static_cast<int>(std::floor(y1 - std::max(radius.lb, radius.rb)));
  const auto row = [&](int y, float height) {
    const float py = static_cast<float>(y) + 0.5f;
    const auto at = [&](int x) {
      return roundedCoverage(rect, radius, static_cast<float>(x) + 0.5f, py);
    };
    Strip s;
    s.y = static_cast<float>(y);
    s.height = height;
    for (int x = px0; x < left; ++x) {
      addSpan(s, static_cast<float>(x), static_cast<float>(x + 1), at(x));
    }
    if (right > left) {
      addSpan(s, static_cast<float>(left), static_cast<float>(right), at(left));
    }
    for (int x = right; x < px1; ++x) {
      addSpan(s, static_cast<float>(x), static_cast<float>(x + 1), at(x));
    }
    if (!s.spans.empty()) {
      out.push_back(std::move(s));
    }
  };
  for (int y = static_cast<int>(std::floor(y0)); y < static_cast<int>(std::ceil(y1)); ++y) {
    if (y == bandTop && bandBottom > bandTop) {
      row(y, static_cast<float>(bandBottom - bandTop));
      y = bandBottom - 1;
      continue;
    }
    row(y, 1.f);
  }
}

void flattenStroke(const Rect& rect, Radius radius, float width, std::vector<Strip>& out) {
  if (width <= kEps || rect.size.x < 0.f || rect.size.y < 0.f) {
    return;
  }
  const float half = width * 0.5f;
  const Rect outer{
    {rect.origin.x - half, rect.origin.y - half}, {rect.size.x + width, rect.size.y + width}
  };
  Radius orad = radius;
  orad.lt += half;
  orad.rt += half;
  orad.lb += half;
  orad.rb += half;
  const Rect inner{
    {rect.origin.x + half, rect.origin.y + half}, {rect.size.x - width, rect.size.y - width}
  };
  const bool hole = inner.size.x > kEps && inner.size.y > kEps;
  Radius irad{};
  if (hole) {
    irad.lt = std::max(0.f, radius.lt - half);
    irad.rt = std::max(0.f, radius.rt - half);
    irad.lb = std::max(0.f, radius.lb - half);
    irad.rb = std::max(0.f, radius.rb - half);
  }
  const int x0 = static_cast<int>(std::floor(outer.origin.x)) - 1;
  const int y0 = static_cast<int>(std::floor(outer.origin.y)) - 1;
  const int x1 = static_cast<int>(std::ceil(outer.origin.x + outer.size.x)) + 1;
  const int y1 = static_cast<int>(std::ceil(outer.origin.y + outer.size.y)) + 1;
  auto covAt = [&](float px, float py) {
    const float outerCov = roundedCoverage(outer, orad, px, py);
    if (!hole) {
      return outerCov;
    }
    return std::max(0.f, outerCov - roundedCoverage(inner, irad, px, py));
  };
  if (!hole) {
    flattenCoverage(x0, y0, x1, y1, out, covAt);
    return;
  }
  // Between the inner corners, pixels more than a pixel inside the hole
  // are covered by both rects and so carry nothing: rows there only
  // sample the two side bands, keeping the cost on the perimeter.
  const float bandTop = inner.origin.y + std::max(irad.lt, irad.rt) + 1.5f;
  const float bandBottom = inner.origin.y + inner.size.y - std::max(irad.lb, irad.rb) - 1.5f;
  const int holeA = static_cast<int>(std::ceil(inner.origin.x)) + 2;
  const int holeB = static_cast<int>(std::floor(inner.origin.x + inner.size.x)) - 2;
  flattenCoverageRows(
    x0,
    y0,
    x1,
    y1,
    out,
    [&](int y, ColumnRange* r) {
      const float py = static_cast<float>(y) + 0.5f;
      if (py < bandTop || py > bandBottom || holeA >= holeB) {
        r[0] = {x0, x1};
        return 1;
      }
      r[0] = {x0, holeA};
      r[1] = {holeB, x1};
      return 2;
    },
    covAt
  );
}

void clipStrips(std::vector<Strip>& strips, const ClipState& clip) {
  if (!clip.active) {
    return;
  }
  if (emptyClip(clip)) {
    strips.clear();
    return;
  }
  std::vector<Strip> clipMask;
  flattenRounded(clip.rect, clip.radius, clipMask);
  std::vector<Strip> out;
  out.reserve(strips.size());
  for (const Strip& s : strips) {
    for (const Strip& m : clipMask) {
      const float y0 = std::max(s.y, m.y);
      const float y1 = std::min(s.y + s.height, m.y + m.height);
      if (y1 <= y0) {
        continue;
      }
      Strip acc;
      acc.y = y0;
      acc.height = y1 - y0;
      for (const StripSpan& a : s.spans) {
        for (const StripSpan& b : m.spans) {
          const float x0 = std::max(a.x0, b.x0);
          const float x1 = std::min(a.x1, b.x1);
          addSpan(acc, x0, x1, a.coverage * b.coverage);
        }
      }
      if (!acc.spans.empty()) {
        out.push_back(std::move(acc));
      }
    }
  }
  strips = std::move(out);
}

void stripsToQuads(const std::vector<Strip>& strips, const Vec4& premul, std::vector<Quad>& quads) {
  for (const Strip& s : strips) {
    for (const StripSpan& sp : s.spans) {
      if (sp.x1 <= sp.x0 || s.height <= 0.f || sp.coverage <= 1e-4f) {
        continue;
      }
      Quad q;
      q.x = sp.x0;
      q.y = s.y;
      q.w = sp.x1 - sp.x0;
      q.h = s.height;
      q.r = premul.x * sp.coverage;
      q.g = premul.y * sp.coverage;
      q.b = premul.z * sp.coverage;
      q.a = premul.w * sp.coverage;
      quads.push_back(q);
    }
  }
}

std::optional<GradientQuad> gradientQuad(
  float x, float y, float w, float h, float coverage, const Matter& m
) {
  if (w <= 0.f || h <= 0.f || coverage <= 1e-4f || !m.isGradient() || m.gradientStopCount <= 0) {
    return std::nullopt;
  }
  GradientQuad q{};
  q.x = x;
  q.y = y;
  q.w = w;
  q.h = h;
  q.coverage = coverage;
  q.kind = m.gradientKind == GradientKind::Radial ? 1 : 0;
  q.p0x = m.gradientP0.x;
  q.p0y = m.gradientP0.y;
  q.p1x = m.gradientP1.x;
  q.p1y = m.gradientP1.y;
  q.radius = m.gradientRadius;
  q.stopCount = static_cast<std::uint8_t>(m.gradientStopCount);
  for (int i = 0; i < m.gradientStopCount; ++i) {
    const GradientStop& s = m.gradientStops[i];
    const Vec4 p = premulLinear(s.color);
    q.offsets[i] = s.offset;
    q.r[i] = p.x;
    q.g[i] = p.y;
    q.b[i] = p.z;
    q.a[i] = p.w;
  }
  return q;
}

void appendGradientQuad(
  std::vector<GradientQuad>& out,
  float x,
  float y,
  float w,
  float h,
  float coverage,
  const Matter& m
) {
  if (const std::optional<GradientQuad> q = gradientQuad(x, y, w, h, coverage, m)) {
    out.push_back(*q);
  }
}

void stripsToGradientQuads(
  const std::vector<Strip>& strips, const Matter& m, std::vector<GradientQuad>& out
) {
  for (const Strip& s : strips) {
    for (const StripSpan& sp : s.spans) {
      if (sp.x1 <= sp.x0 || s.height <= 0.f) {
        continue;
      }
      appendGradientQuad(out, sp.x0, s.y, sp.x1 - sp.x0, s.height, sp.coverage, m);
    }
  }
}

}  // namespace glim::paint
