#include <glim/paint/Reuse.h>

#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <limits>
#include <unordered_map>
#include <variant>
#include <vector>

#include "Strip.h"

namespace glim::paint {
namespace {

// FNV-1a 64.
constexpr std::uint64_t kFnvOffset = 1469598103934665603ull;
constexpr std::uint64_t kFnvPrime = 1099511628211ull;

struct Hasher {
  std::uint64_t h = kFnvOffset;
  void u32(std::uint32_t v) {
    for (int i = 0; i < 4; ++i) {
      h ^= static_cast<std::uint64_t>((v >> (i * 8)) & 0xffu);
      h *= kFnvPrime;
    }
  }
  void u64(std::uint64_t v) {
    u32(static_cast<std::uint32_t>(v & 0xffffffffull));
    u32(static_cast<std::uint32_t>(v >> 32));
  }
  void f32(float v) {
    std::uint32_t b = 0;
    std::memcpy(&b, &v, sizeof(b));
    u32(b);
  }
  void boolean(bool v) { u32(v ? 1u : 0u); }
  void bytes(const void* data, std::size_t n) {
    const auto* p = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < n; ++i) {
      h ^= static_cast<std::uint64_t>(p[i]);
      h *= kFnvPrime;
    }
  }
};

// Bucket pixelRatio so jitter does not thrash the cache.
float bucketPixelRatio(float pr) {
  if (!(pr > 0.f)) {
    return 1.f;
  }
  return std::floor(pr * 32.f + 0.5f) / 32.f;
}

// h takes geometry; px takes what only pixels show (image content,
// foreign handles), so a key can leave pixels out.
struct FpContext {
  Hasher h;
  Hasher px;
  Vec2 origin{};
  bool hasForeign = false;
  bool has3D = false;
  // Slots are append-only; validate against the live slot so cross-store ids never alias.
  std::unordered_map<std::uint32_t, SceneHashCache::Entry> imageFp;
  std::optional<std::reference_wrapper<const ImageStore>> images;
};

void hashRect(FpContext& ctx, const Rect& r, bool normalize);
void hashPoint(FpContext& ctx, Vec2 p, bool normalize);

std::uint64_t mix64(std::uint64_t x) {
  x ^= x >> 33;
  x *= 0xff51afd7ed558ccdull;
  x ^= x >> 33;
  x *= 0xc4ceb9fe1a85ec53ull;
  return x ^ (x >> 33);
}

std::uint64_t hashPixels(const std::uint8_t* p, std::size_t n) {
  constexpr std::uint64_t kLaneSeed[4] = {
    0x9e3779b97f4a7c15ull, 0xbf58476d1ce4e5b9ull, 0x94d049bb133111ebull, 0x2545f4914f6cdd1dull
  };
  std::uint64_t lanes[4] = {kLaneSeed[0], kLaneSeed[1], kLaneSeed[2], kLaneSeed[3]};
  std::size_t i = 0;
  for (; i + 32 <= n; i += 32) {
    for (int l = 0; l < 4; ++l) {
      std::uint64_t w = 0;
      std::memcpy(&w, p + i + l * 8, 8);
      lanes[l] = std::rotl((lanes[l] ^ w) * kFnvPrime, 29);
    }
  }
  Hasher tail;
  tail.bytes(p + i, n - i);
  std::uint64_t h = mix64(tail.h);
  for (const std::uint64_t lane : lanes) h = mix64(h ^ mix64(lane));
  return h;
}

std::uint64_t fingerprintSampled(const StoredImage& img) {
  Hasher h;
  h.u32(static_cast<std::uint32_t>(img.width));
  h.u32(static_cast<std::uint32_t>(img.height));
  h.u64(static_cast<std::uint64_t>(img.rgba.size()));
  if (!img.rgba.empty()) {
    h.u64(hashPixels(img.rgba.data(), img.rgba.size()));
  }
  return h.h;
}

void hashImageRef(FpContext& ctx, std::uint32_t imageId) {
  ctx.h.u32(imageId);
  if (imageId == 0 || !ctx.images) {
    return;
  }
  auto img = ctx.images->get().get(imageId);
  if (!img) {
    return;
  }
  const StoredImage& im = img->get();
  ctx.h.u32(static_cast<std::uint32_t>(im.width));
  ctx.h.u32(static_cast<std::uint32_t>(im.height));
  if (im.foreign) {
    // Volatile (video): native handle in the key; scene uncacheable.
    ctx.hasForeign = true;
    ctx.px.u64(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(im.native)));
    ctx.px.u32(static_cast<std::uint32_t>(im.format));
    return;
  }
  auto it = ctx.imageFp.find(imageId);
  if (it != ctx.imageFp.end() && it->second.ptr == &im && it->second.w == im.width &&
      it->second.h == im.height && it->second.bytes == im.rgba.size()) {
    ctx.px.u64(it->second.fp);
    return;
  }
  SceneHashCache::Entry entry;
  entry.ptr = &im;
  entry.w = im.width;
  entry.h = im.height;
  entry.bytes = im.rgba.size();
  entry.fp = fingerprintSampled(im);
  ctx.imageFp[imageId] = entry;
  ctx.px.u64(entry.fp);
}

void hashMatter(FpContext& ctx, const Matter& m, bool normalize) {
  ctx.h.u32(static_cast<std::uint32_t>(m.kind));
  ctx.h.u32(m.color.rgba);
  ctx.h.f32(m.uv.origin.x);
  ctx.h.f32(m.uv.origin.y);
  ctx.h.f32(m.uv.size.x);
  ctx.h.f32(m.uv.size.y);
  hashImageRef(ctx, m.imageId);
  if (m.isGradient()) {
    ctx.h.u32(static_cast<std::uint32_t>(m.gradientKind));
    hashPoint(ctx, m.gradientP0, normalize);
    hashPoint(ctx, m.gradientP1, normalize);
    ctx.h.f32(m.gradientRadius);
    ctx.h.u32(static_cast<std::uint32_t>(m.gradientStopCount));
    for (int i = 0; i < m.gradientStopCount; ++i) {
      ctx.h.f32(m.gradientStops[i].offset);
      ctx.h.u32(m.gradientStops[i].color.rgba);
    }
  }
}

void hashRadius(FpContext& ctx, const Radius& r) {
  ctx.h.f32(r.lt);
  ctx.h.f32(r.rt);
  ctx.h.f32(r.lb);
  ctx.h.f32(r.rb);
}

void hashShape(FpContext& ctx, const Shape& s, bool normalize);

void hashGroup(FpContext& ctx, const Group& g, int windowLevel);
SubtreeKey keyGroup(FpContext& ctx, const Group& g, int windowLevel, std::vector<SubtreeKey>* out);

// Only root-level quantities live in window space; deeper levels hash raw.
Vec2 windowOrigin(const Group& root) {
  float x = std::numeric_limits<float>::infinity();
  float y = std::numeric_limits<float>::infinity();
  const auto consider = [&](float px, float py) {
    if (px < x) {
      x = px;
    }
    if (py < y) {
      y = py;
    }
  };
  const auto considerRect = [&](const Rect& r) {
    if (r.size.x > 0.f && r.size.y > 0.f) {
      consider(r.origin.x, r.origin.y);
    }
  };
  // Gradient geometry can exceed its rect; anchor it too.
  const auto considerMatter = [&](const Matter& m) {
    if (!m.isGradient()) {
      return;
    }
    consider(m.gradientP0.x, m.gradientP0.y);
    consider(m.gradientP1.x, m.gradientP1.y);
  };
  considerRect(root.params.bounds);
  if (hasClip(root.params)) {
    considerRect(root.params.clip);
  }
  for (const Shape& s : root.shapes) {
    if (const auto* f = std::get_if<FillRect>(&s)) {
      considerRect(f->rect);
      considerMatter(f->matter);
    } else if (const auto* r = std::get_if<FillRounded>(&s)) {
      considerRect(r->rect);
      considerMatter(r->matter);
    } else if (const auto* st = std::get_if<Stroke>(&s)) {
      considerRect(st->rect);
      considerMatter(st->matter);
    } else if (const auto* b = std::get_if<Blit>(&s)) {
      considerRect(b->rect);
    } else if (const auto* run = std::get_if<GlyphRun>(&s)) {
      consider(run->origin.x, run->origin.y);
      for (const GlyphQuad& q : run->glyphs) {
        considerRect(q.dest);
      }
    } else if (const auto* hole = std::get_if<SlotHole>(&s)) {
      considerRect(hole->rect);
    }
  }
  for (const auto& child : root.children) {
    if (child) {
      consider(child->params.transform.m[12], child->params.transform.m[13]);
    }
  }
  if (x == std::numeric_limits<float>::infinity()) {
    return {};
  }
  return {x, y};
}

void hashSceneInto(FpContext& ctx, const Scene& scene, float pixelRatio) {
  ctx.images = scene.images;
  ctx.origin = windowOrigin(scene.root);
  ctx.h.f32(scene.logicalSize.x);
  ctx.h.f32(scene.logicalSize.y);
  ctx.h.f32(bucketPixelRatio(pixelRatio));
  hashGroup(ctx, scene.root, 0);
}
void hashRect(FpContext& ctx, const Rect& r, bool normalize) {
  // Empty rects are unset; normalizing them would break translation-only hits.
  const bool placed = normalize && r.size.x > 0.f && r.size.y > 0.f;
  ctx.h.f32(placed ? r.origin.x - ctx.origin.x : r.origin.x);
  ctx.h.f32(placed ? r.origin.y - ctx.origin.y : r.origin.y);
  ctx.h.f32(r.size.x);
  ctx.h.f32(r.size.y);
}

void hashPoint(FpContext& ctx, Vec2 p, bool normalize) {
  ctx.h.f32(normalize ? p.x - ctx.origin.x : p.x);
  ctx.h.f32(normalize ? p.y - ctx.origin.y : p.y);
}

// Column-major Mat4: m[12], m[13] are the XY translation. A Group's own
// key leaves its translation out; its parent's deep key holds it.
void hashLinear(FpContext& ctx, const Mat4& t) {
  if (t.is3D()) {
    ctx.has3D = true;
  }
  for (int i = 0; i < 16; ++i) {
    if (i != 12 && i != 13) {
      ctx.h.f32(t.m[i]);
    }
  }
}

void hashTranslation(Hasher& h, const Mat4& t, bool normalize, Vec2 origin) {
  h.f32(normalize ? t.m[12] - origin.x : t.m[12]);
  h.f32(normalize ? t.m[13] - origin.y : t.m[13]);
}

void hashShape(FpContext& ctx, const Shape& s, bool normalize) {
  ctx.h.u32(static_cast<std::uint32_t>(s.index()));
  if (const auto* f = std::get_if<FillRect>(&s)) {
    hashRect(ctx, f->rect, normalize);
    hashMatter(ctx, f->matter, normalize);
  } else if (const auto* r = std::get_if<FillRounded>(&s)) {
    hashRect(ctx, r->rect, normalize);
    hashRadius(ctx, r->radius);
    hashMatter(ctx, r->matter, normalize);
  } else if (const auto* c = std::get_if<FillChamfer>(&s)) {
    hashRect(ctx, c->rect, normalize);
    ctx.h.f32(c->cut);
    hashMatter(ctx, c->matter, normalize);
  } else if (const auto* st = std::get_if<Stroke>(&s)) {
    hashRect(ctx, st->rect, normalize);
    hashRadius(ctx, st->radius);
    ctx.h.f32(st->width);
    hashMatter(ctx, st->matter, normalize);
  } else if (const auto* sc = std::get_if<StrokeChamfer>(&s)) {
    hashRect(ctx, sc->rect, normalize);
    ctx.h.f32(sc->cut);
    ctx.h.f32(sc->width);
    hashMatter(ctx, sc->matter, normalize);
  } else if (const auto* a = std::get_if<Arc>(&s)) {
    hashPoint(ctx, a->center, normalize);
    ctx.h.f32(a->radius);
    ctx.h.f32(a->thickness);
    ctx.h.f32(a->startDeg);
    ctx.h.f32(a->sweepDeg);
    hashMatter(ctx, a->matter, normalize);
  } else if (const auto* pl = std::get_if<Polyline>(&s)) {
    ctx.h.u64(static_cast<std::uint64_t>(pl->points.size()));
    for (const Vec2& p : pl->points) {
      hashPoint(ctx, p, normalize);
    }
    ctx.h.f32(pl->width);
    ctx.h.f32(pl->dotPitch);
    hashMatter(ctx, pl->matter, normalize);
  } else if (const auto* b = std::get_if<Blit>(&s)) {
    hashRect(ctx, b->rect, normalize);
    hashMatter(ctx, b->matter, normalize);
  } else if (const auto* run = std::get_if<GlyphRun>(&s)) {
    hashPoint(ctx, run->origin, normalize);
    ctx.h.f32(run->sizePx);
    ctx.h.u32(run->color.rgba);
    hashImageRef(ctx, run->imageId);
    ctx.h.u64(static_cast<std::uint64_t>(run->glyphs.size()));
    for (const GlyphQuad& q : run->glyphs) {
      hashRect(ctx, q.dest, normalize);
      ctx.h.f32(q.uv.origin.x);
      ctx.h.f32(q.uv.origin.y);
      ctx.h.f32(q.uv.size.x);
      ctx.h.f32(q.uv.size.y);
    }
  } else if (const auto* hole = std::get_if<SlotHole>(&s)) {
    hashRect(ctx, hole->rect, normalize);
    ctx.h.u32(hole->id);
  }
}

// One Group's keys, children first (see SubtreeKey). Level 0 (the root)
// hashes its content window-relative, level 1 its translation; deeper
// levels hash raw. `out`, when given, collects keys in visit order.
SubtreeKey keyGroup(FpContext& ctx, const Group& g, int windowLevel, std::vector<SubtreeKey>* out) {
  const std::size_t at = out ? out->size() : 0;
  if (out) {
    out->push_back({});
  }
  const Hasher outerH = ctx.h;
  const Hasher outerPx = ctx.px;
  ctx.h = Hasher{};
  ctx.px = Hasher{};
  const GroupParams& p = g.params;
  const bool windowContent = windowLevel == 0;
  ctx.h.f32(p.opacity);
  hashLinear(ctx, p.transform);
  hashRect(ctx, p.bounds, windowContent);
  ctx.h.boolean(p.isolate);
  ctx.h.u32(static_cast<std::uint32_t>(p.blend));
  hashRect(ctx, p.clip, windowContent);
  hashRadius(ctx, p.clipRadius);
  ctx.h.f32(snapBackdropSigma(p.backdropBlur));
  ctx.h.boolean(p.backdropFlat);
  ctx.h.boolean(p.lens.has_value());
  if (p.lens.has_value()) {
    const Lens& gl = *p.lens;
    ctx.h.u32(static_cast<std::uint32_t>(gl.variant));
    ctx.h.u32(static_cast<std::uint32_t>(gl.material));
    ctx.h.u32(gl.tint.rgba);
    ctx.h.boolean(gl.interactive);
    ctx.h.f32(gl.ior);
    ctx.h.f32(gl.thicknessPx);
    ctx.h.f32(gl.mergeKPx);
    ctx.h.f32(gl.refDistance);
    ctx.h.f32(gl.dispersion);
    ctx.h.boolean(gl.flatten);
    ctx.h.u32(static_cast<std::uint32_t>(gl.edge));
    ctx.h.f32(gl.transmit);
    ctx.h.f32(gl.rippleAmp);
    // Time only through what it drives: resting swells hash the same phase.
    ctx.h.f32(lensRipples(gl) ? gl.timeSec : 0.f);
    ctx.h.f32(lensSwellPhase(gl));
    ctx.h.f32(gl.envSoft);
    ctx.h.f32(gl.absorbK);
    ctx.h.f32(gl.swellAmp);
    ctx.h.f32(gl.swellScale.x);
    ctx.h.f32(gl.swellScale.y);
    ctx.h.f32(gl.envLight);
  }
  ctx.h.boolean(p.glassContainer);
  ctx.h.boolean(p.shadow.has_value());
  if (p.shadow.has_value()) {
    ctx.h.f32(snapShadowSigma(p.shadow->sigma));
    ctx.h.f32(p.shadow->offset.x);
    ctx.h.f32(p.shadow->offset.y);
    ctx.h.u32(p.shadow->color.rgba);
    ctx.h.f32(p.shadow->expandPx);
  }
  ctx.h.f32(snapContentSigma(p.contentBlur));
  ctx.h.boolean(p.fade.has_value());
  if (p.fade.has_value()) {
    hashPoint(ctx, p.fade->from, windowContent);
    hashPoint(ctx, p.fade->to, windowContent);
    ctx.h.f32(p.fade->fromAlpha);
    ctx.h.f32(p.fade->toAlpha);
  }
  ctx.h.u32(p.semantic);
  const int childLevel = windowLevel >= 2 ? 2 : windowLevel + 1;
  struct Child {
    const Group* group;
    SubtreeKey key;
  };
  std::vector<Child> children;
  visitGroup(
    g,
    [&](const Shape& s) { hashShape(ctx, s, windowContent); },
    [&](const Group& child) {
      ctx.h.u32(0x63686c64u);  // 'chld': a child's slot in the order
      children.push_back({&child, keyGroup(ctx, child, childLevel, out)});
    }
  );
  SubtreeKey key;
  key.self = ctx.h.h;
  Hasher deep;
  deep.u64(key.self);
  Hasher pixels;
  pixels.u64(ctx.px.h);
  for (const Child& c : children) {
    hashTranslation(deep, c.group->params.transform, childLevel == 1, ctx.origin);
    deep.u64(c.key.deep);
    pixels.u64(c.key.pixels);
  }
  key.deep = deep.h;
  pixels.u64(key.deep);
  key.pixels = pixels.h;
  ctx.h = outerH;
  ctx.px = outerPx;
  if (out) {
    (*out)[at] = key;
  }
  return key;
}

// A Group as one item of an enclosing hash: its translation at its level,
// then its pixels key.
void hashGroup(FpContext& ctx, const Group& g, int windowLevel) {
  const SubtreeKey key = keyGroup(ctx, g, windowLevel, nullptr);
  hashTranslation(ctx.h, g.params.transform, windowLevel == 1, ctx.origin);
  ctx.h.u64(key.pixels);
}

// ---- Tile dirty tracking -------------------------------------------------
//
// Coarse kTileSize tiles carry item hashes; the diff is an advisory dirty count.
// Over-marking is safe; item bounds stay conservative. SlotHoles emit no coverage.

namespace {

Rect unionTileRect(Rect a, Rect b) {
  if (a.size.x <= 0.f || a.size.y <= 0.f) {
    return b;
  }
  if (b.size.x <= 0.f || b.size.y <= 0.f) {
    return a;
  }
  const float x0 = std::min(a.origin.x, b.origin.x);
  const float y0 = std::min(a.origin.y, b.origin.y);
  const float x1 = std::max(a.origin.x + a.size.x, b.origin.x + b.size.x);
  const float y1 = std::max(a.origin.y + a.size.y, b.origin.y + b.size.y);
  return {{x0, y0}, {x1 - x0, y1 - y0}};
}

Rect shapeTileBounds(const Shape& s) {
  if (const auto* f = std::get_if<FillRect>(&s)) {
    return f->rect;
  }
  if (const auto* r = std::get_if<FillRounded>(&s)) {
    return r->rect;
  }
  if (const auto* st = std::get_if<Stroke>(&s)) {
    const float o = std::max(0.f, st->width) * 0.5f;
    return {
      {st->rect.origin.x - o, st->rect.origin.y - o},
      {st->rect.size.x + o * 2.f, st->rect.size.y + o * 2.f}
    };
  }
  if (const auto* b = std::get_if<Blit>(&s)) {
    return b->rect;
  }
  if (const auto* run = std::get_if<GlyphRun>(&s)) {
    Rect out{};
    for (const GlyphQuad& q : run->glyphs) {
      out = unionTileRect(out, q.dest);
    }
    return out;
  }
  return {};
}

bool isAxisAligned2D(const Mat4& t) {
  if (t.is3D()) {
    return false;
  }
  return std::fabs(t.m[1]) <= 1e-5f && std::fabs(t.m[4]) <= 1e-5f;
}

// Conservative by design.
Rect childTileBounds(const Group& child, Vec2 fallback) {
  Rect local = child.params.bounds;
  local = unionTileRect(local, contentBounds(child));
  if (hasClip(child.params)) {
    local = unionTileRect(local, Rect{child.params.clip.origin, child.params.clip.size});
  }
  if (local.size.x <= 0.f || local.size.y <= 0.f) {
    return {};
  }
  if (!isAxisAligned2D(child.params.transform)) {
    return {{0.f, 0.f}, fallback};
  }
  return transformRect(child.params.transform, local);
}

struct TileItem {
  Rect bounds{};
  std::uint64_t hash = 0;
};

std::uint64_t hashTileItemShape(FpContext& base, const Shape& s) {
  FpContext tmp;
  tmp.origin = base.origin;
  tmp.images = base.images;
  tmp.imageFp = base.imageFp;
  tmp.h.u32(0x74696c65u);  // 'tile': domain tag so item hashes never alias group hashes
  hashShape(tmp, s, true);
  base.imageFp = tmp.imageFp;
  tmp.h.u64(tmp.px.h);
  return tmp.h.h;
}

std::uint64_t hashTileItemGroup(FpContext& base, const Group& g) {
  FpContext tmp;
  tmp.origin = base.origin;
  tmp.images = base.images;
  tmp.imageFp = base.imageFp;
  tmp.h.u32(0x74696c65u);
  hashGroup(tmp, g, 1);
  base.imageFp = tmp.imageFp;
  if (tmp.hasForeign) {
    base.hasForeign = true;
  }
  return tmp.h.h;
}

struct TileGrid {
  int tx = 0;
  int ty = 0;
  std::vector<std::uint64_t> hash;
};

// Bounds are logical; tiles are kTileSize device px at the bucketed ratio.
void splatItem(TileGrid& grid, const TileItem& item, float pr) {
  if (item.bounds.size.x <= 0.f || item.bounds.size.y <= 0.f || grid.tx <= 0 || grid.ty <= 0 ||
      !(pr > 0.f)) {
    return;
  }
  const float x0 = std::min(item.bounds.origin.x, item.bounds.origin.x + item.bounds.size.x);
  const float y0 = std::min(item.bounds.origin.y, item.bounds.origin.y + item.bounds.size.y);
  const float x1 = std::max(item.bounds.origin.x, item.bounds.origin.x + item.bounds.size.x);
  const float y1 = std::max(item.bounds.origin.y, item.bounds.origin.y + item.bounds.size.y);
  const float tile = static_cast<float>(kTileSize);
  int tx0 = static_cast<int>(std::floor(x0 * pr / tile));
  int ty0 = static_cast<int>(std::floor(y0 * pr / tile));
  int tx1 = static_cast<int>(std::floor((x1 - 1e-3f) * pr / tile));
  int ty1 = static_cast<int>(std::floor((y1 - 1e-3f) * pr / tile));
  tx0 = std::max(0, std::min(tx0, grid.tx - 1));
  ty0 = std::max(0, std::min(ty0, grid.ty - 1));
  tx1 = std::max(0, std::min(tx1, grid.tx - 1));
  ty1 = std::max(0, std::min(ty1, grid.ty - 1));
  for (int ty = ty0; ty <= ty1; ++ty) {
    for (int tx = tx0; tx <= tx1; ++tx) {
      std::uint64_t& h = grid.hash[static_cast<std::size_t>(ty * grid.tx + tx)];
      h ^= item.hash + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    }
  }
}

TileGrid computeTileGrid(const Scene& scene, FpContext& base, float prBucket) {
  TileGrid grid;
  if (!(scene.logicalSize.x > 0.f) || !(scene.logicalSize.y > 0.f) || !(prBucket > 0.f)) {
    return grid;
  }
  const float tile = static_cast<float>(kTileSize);
  grid.tx = std::max(1, static_cast<int>(std::ceil(scene.logicalSize.x * prBucket / tile)));
  grid.ty = std::max(1, static_cast<int>(std::ceil(scene.logicalSize.y * prBucket / tile)));
  grid.hash.assign(static_cast<std::size_t>(grid.tx * grid.ty), kFnvOffset);
  const Group& root = scene.root;
  for (const Shape& s : root.shapes) {
    if (std::holds_alternative<SlotHole>(s)) {
      continue;
    }
    TileItem item{shapeTileBounds(s), hashTileItemShape(base, s)};
    splatItem(grid, item, prBucket);
  }
  for (const auto& child : root.children) {
    if (!child) {
      continue;
    }
    TileItem item{childTileBounds(*child, scene.logicalSize), hashTileItemGroup(base, *child)};
    splatItem(grid, item, prBucket);
  }
  return grid;
}

unsigned diffTileGrids(const TileGrid& cur, const TileGrid& last) {
  if (cur.tx != last.tx || cur.ty != last.ty || cur.hash.size() != last.hash.size()) {
    return static_cast<unsigned>(cur.hash.size());
  }
  unsigned dirty = 0;
  for (std::size_t i = 0; i < cur.hash.size(); ++i) {
    if (cur.hash[i] != last.hash[i]) {
      ++dirty;
    }
  }
  return dirty;
}

Rect dirtyUnion(const TileGrid& cur, const TileGrid& last, Vec2 logical, float pr) {
  if (cur.tx <= 0 || cur.ty <= 0 || !(pr > 0.f)) {
    return {};
  }
  if (cur.tx != last.tx || cur.ty != last.ty || cur.hash.size() != last.hash.size()) {
    return {{0.f, 0.f}, logical};
  }
  const float tile = static_cast<float>(kTileSize);
  Rect out{};
  bool init = false;
  for (int ty = 0; ty < cur.ty; ++ty) {
    for (int tx = 0; tx < cur.tx; ++tx) {
      const std::size_t i = static_cast<std::size_t>(ty * cur.tx + tx);
      if (cur.hash[i] == last.hash[i]) {
        continue;
      }
      const float x0 = static_cast<float>(tx) * tile / pr;
      const float y0 = static_cast<float>(ty) * tile / pr;
      const float x1 = static_cast<float>(tx + 1) * tile / pr;
      const float y1 = static_cast<float>(ty + 1) * tile / pr;
      Rect t{{x0, y0}, {x1 - x0, y1 - y0}};
      if (!init) {
        out = t;
        init = true;
      } else {
        const float nx0 = std::min(out.origin.x, t.origin.x);
        const float ny0 = std::min(out.origin.y, t.origin.y);
        const float nx1 = std::max(out.origin.x + out.size.x, t.origin.x + t.size.x);
        const float ny1 = std::max(out.origin.y + out.size.y, t.origin.y + t.size.y);
        out.origin.x = nx0;
        out.origin.y = ny0;
        out.size.x = nx1 - nx0;
        out.size.y = ny1 - ny0;
      }
    }
  }
  if (!init) {
    return {};
  }
  out.origin.x = std::max(0.f, out.origin.x);
  out.origin.y = std::max(0.f, out.origin.y);
  if (logical.x > 0.f) {
    out.size.x = std::min(out.size.x, logical.x - out.origin.x);
  }
  if (logical.y > 0.f) {
    out.size.y = std::min(out.size.y, logical.y - out.origin.y);
  }
  return out;
}

}  // namespace

// Translation shifts top-level quads and isolate dests; surface-relative contents are
// unchanged, but window-relative dest UVs must be recomputed.
void rebaseIsolateUv(Isolate& iso, Vec2 logicalSize) {
  if (logicalSize.x <= 0.f || logicalSize.y <= 0.f) {
    return;
  }
  if (iso.backdropSigma > 0.f) {
    iso.backdropU0 = iso.destX / logicalSize.x;
    iso.backdropV0 = iso.destY / logicalSize.y;
    iso.backdropU1 = (iso.destX + iso.destW) / logicalSize.x;
    iso.backdropV1 = (iso.destY + iso.destH) / logicalSize.y;
  }
  if (iso.hasGlass) {
    iso.glassU0 = iso.destX / logicalSize.x;
    iso.glassV0 = iso.destY / logicalSize.y;
    iso.glassU1 = (iso.destX + iso.destW) / logicalSize.x;
    iso.glassV1 = (iso.destY + iso.destH) / logicalSize.y;
  }
}

void offsetPacket(FramePacket& packet, float dx, float dy) {
  if (dx == 0.f && dy == 0.f) {
    return;
  }
  for (Quad& q : packet.quads) {
    q.x += dx;
    q.y += dy;
  }
  for (BlitQuad& q : packet.blits) {
    q.x += dx;
    q.y += dy;
  }
  for (GradientQuad& q : packet.gradients) {
    q.x += dx;
    q.y += dy;
    q.p0x += dx;
    q.p0y += dy;
    q.p1x += dx;
    q.p1y += dy;
  }
  for (Isolate& iso : packet.isolates) {
    iso.destX += dx;
    iso.destY += dy;
    if (clipOf(iso).active) {
      iso.clip.origin.x += dx;
      iso.clip.origin.y += dy;
    }
    rebaseIsolateUv(iso, packet.logicalSize);
  }
}

}  // namespace

struct ReuseCache::Impl {
  struct Entry {
    std::uint64_t hash = 0;
    Vec2 origin{};
    Vec2 logicalSize{};
    float prBucket = 1.f;
    bool has3D = false;
    FramePacket packet;
    TileGrid tiles;
  };
  static constexpr std::size_t kMaxEntries = 8;
  std::deque<std::uint64_t> order;
  std::unordered_map<std::uint64_t, Entry> entries;
  SceneHashCache imageFp;
  // Tile hashes describe the last frame, independent of packet entries.
  TileGrid lastTiles;
  bool hasTiles = false;
};

ReuseCache::ReuseCache() : impl_(std::make_unique<Impl>()) {}
ReuseCache::~ReuseCache() = default;

void ReuseCache::clear() {
  impl_->entries.clear();
  impl_->order.clear();
  impl_->imageFp.images.clear();
  impl_->lastTiles = TileGrid{};
  impl_->hasTiles = false;
}

std::size_t ReuseCache::size() const { return impl_->entries.size(); }

std::uint64_t hashSceneStructure(
  const Scene& scene, float pixelRatio, Vec2* outOrigin, bool* outHasForeign, bool* outHas3D
) {
  SceneHashCache cache;
  return hashSceneStructure(scene, pixelRatio, cache, outOrigin, outHasForeign, outHas3D);
}

std::uint64_t hashSceneStructure(
  const Scene& scene,
  float pixelRatio,
  SceneHashCache& cache,
  Vec2* outOrigin,
  bool* outHasForeign,
  bool* outHas3D
) {
  FpContext ctx;
  ctx.imageFp = cache.images;
  hashSceneInto(ctx, scene, pixelRatio);
  cache.images = ctx.imageFp;
  if (outOrigin) {
    *outOrigin = ctx.origin;
  }
  if (outHasForeign) {
    *outHasForeign = ctx.hasForeign;
  }
  if (outHas3D) {
    *outHas3D = ctx.has3D;
  }
  return ctx.h.h;
}

std::vector<SubtreeKey> hashSubtrees(const Scene& scene, SceneHashCache& cache) {
  FpContext ctx;
  ctx.imageFp = cache.images;
  ctx.images = scene.images;
  ctx.origin = windowOrigin(scene.root);
  std::vector<SubtreeKey> keys;
  keyGroup(ctx, scene.root, 0, &keys);
  cache.images = ctx.imageFp;
  return keys;
}

FrameKey frameKeyOf(const Scene& scene, float pixelRatio, SceneHashCache& cache) {
  FrameKey k;
  bool hasForeign = false;
  k.hash = hashSceneStructure(scene, pixelRatio, cache, &k.origin, &hasForeign);
  k.reusable = !hasForeign;
  k.logical = scene.logicalSize;
  k.prBucket = bucketPixelRatio(pixelRatio);
  return k;
}

bool RepeatGate::repeats(const FrameKey& key) const {
  return hasLast_ && key.reusable && presented_ >= kWarmupFrames && key.hash == last_.hash &&
         key.origin.x == last_.origin.x && key.origin.y == last_.origin.y &&
         key.logical.x == last_.logical.x && key.logical.y == last_.logical.y &&
         key.prBucket == last_.prBucket;
}

void RepeatGate::presented(const FrameKey& key) {
  last_ = key;
  hasLast_ = true;
  if (presented_ < kWarmupFrames) {
    ++presented_;
  }
}

FramePacket ReuseCache::encode(const Scene& scene, float pixelRatio) {
  const auto t0 = std::chrono::steady_clock::now();
  // Seed the fingerprint cache so image bytes hash once per imageId.
  FpContext probe;
  probe.imageFp = impl_->imageFp.images;
  hashSceneInto(probe, scene, pixelRatio);
  impl_->imageFp.images = probe.imageFp;

  const std::uint64_t hash = probe.h.h;
  const float prBucket = bucketPixelRatio(pixelRatio);
  const auto finish = [&](FramePacket pkt) {
    pkt.stats.encodeMs =
      std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return pkt;
  };

  auto it = impl_->entries.find(hash);
  const bool exactHit =
    it != impl_->entries.end() && probe.origin.x == it->second.origin.x &&
    probe.origin.y == it->second.origin.y && !probe.hasForeign && !probe.has3D &&
    !it->second.has3D && it->second.logicalSize.x == scene.logicalSize.x &&
    it->second.logicalSize.y == scene.logicalSize.y && it->second.prBucket == prBucket;
  if (exactHit) {
    FramePacket hit = it->second.packet;
    hit.stats.reuseHits = 1;
    hit.stats.reuseMisses = 0;
    hit.stats.dirtyTiles = 0;
    hit.dirtyRect = {};
    return finish(hit);
  }
  const TileGrid curTiles = computeTileGrid(scene, probe, prBucket);
  impl_->imageFp.images = probe.imageFp;
  const unsigned dirty = impl_->hasTiles ? diffTileGrids(curTiles, impl_->lastTiles)
                                         : static_cast<unsigned>(curTiles.hash.size());
  Rect dirtyRect{};
  if (impl_->hasTiles) {
    dirtyRect = dirtyUnion(curTiles, impl_->lastTiles, scene.logicalSize, prBucket);
  } else {
    dirtyRect = {{0.f, 0.f}, scene.logicalSize};
  }
  TileGrid prevTiles = impl_->hasTiles ? impl_->lastTiles : TileGrid{};
  bool hadPrev = impl_->hasTiles;
  impl_->lastTiles = curTiles;
  impl_->hasTiles = true;

  auto hitIt = impl_->entries.find(hash);
  if (hitIt != impl_->entries.end() && !probe.hasForeign && !probe.has3D && !hitIt->second.has3D &&
      hitIt->second.logicalSize.x == scene.logicalSize.x &&
      hitIt->second.logicalSize.y == scene.logicalSize.y && hitIt->second.prBucket == prBucket) {
    FramePacket hit = hitIt->second.packet;
    offsetPacket(
      hit, probe.origin.x - hitIt->second.origin.x, probe.origin.y - hitIt->second.origin.y
    );
    hit.stats.reuseHits = 1;
    hit.stats.reuseMisses = 0;
    hit.stats.dirtyTiles = dirty;
    hit.dirtyRect = dirtyRect;
    hitIt->second.tiles = curTiles;
    return finish(hit);
  }

  FramePacket fresh = glim::paint::encode(scene, pixelRatio);
  fresh.stats.reuseHits = 0;
  fresh.stats.reuseMisses = 1;
  fresh.stats.dirtyTiles = dirty;
  fresh.dirtyRect = dirtyRect;
  if (!probe.hasForeign) {
    if (impl_->entries.size() >= Impl::kMaxEntries) {
      impl_->entries.erase(impl_->order.front());
      impl_->order.pop_front();
    }
    Impl::Entry entry;
    entry.hash = hash;
    entry.origin = probe.origin;
    entry.logicalSize = scene.logicalSize;
    entry.prBucket = prBucket;
    entry.has3D = probe.has3D;
    entry.packet = fresh;
    entry.tiles = curTiles;
    impl_->entries.emplace(hash, std::move(entry));
    impl_->order.push_back(hash);
  } else {
    (void)prevTiles;
    (void)hadPrev;
  }
  return finish(fresh);
}

FramePacket encodeWithReuse(const Scene& scene, ReuseCache& cache, float pixelRatio) {
  return cache.encode(scene, pixelRatio);
}

}  // namespace glim::paint
