// Every Scene field a renderer reads must reach the frame key: a field the
// hash skips lets the repeat check present the last frame for a changed scene.
// Each struct's members are bound by name below, so a new member fails to
// build until it is listed, and the table check then needs its change.
//
// The same Lens table gates glass fusion: merge melts adjacent glass markers
// into one plate, shaded with one lens, only when their lenses match.

#include <glim/paint/Reuse.h>
#include <glim/paint/Scene.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace glim;
using namespace glim::paint;

int failures = 0;

void expect(bool ok, const std::string& what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
}

std::size_t members(const Vec2& v) {
  [[maybe_unused]] const auto& [x, y] = v;
  return 2;
}
std::size_t members(const Rect& v) {
  [[maybe_unused]] const auto& [origin, size] = v;
  return 2;
}
std::size_t members(const Mat4& v) {
  [[maybe_unused]] const auto& [m] = v;
  return 1;
}
std::size_t members(const Color& v) {
  [[maybe_unused]] const auto& [rgba] = v;
  return 1;
}
std::size_t members(const Radius& v) {
  [[maybe_unused]] const auto& [lt, rt, lb, rb] = v;
  return 4;
}
std::size_t members(const Fade& v) {
  [[maybe_unused]] const auto& [from, to, fromAlpha, toAlpha] = v;
  return 4;
}
std::size_t members(const GradientStop& v) {
  [[maybe_unused]] const auto& [offset, color] = v;
  return 2;
}
std::size_t members(const Matter& v) {
  [[maybe_unused]] const auto& [kind, color, imageId, uv, gradientKind, p0, p1, radius, count, stops] =
    v;
  return 10;
}
std::size_t members(const LensMotion& v) {
  [[maybe_unused]] const auto& [period, travel, moveShare, curve, bounce] = v;
  return 5;
}
std::size_t members(const Lens& v) {
  [[maybe_unused]] const auto& [variant, material, tint, interactive, ior, thicknessPx, mergeKPx, refDistance, dispersion, flatten, edge, transmit, rippleAmp, timeSec, envSoft, absorbK, swellAmp, swellScale, motion, envLight] =
    v;
  return 20;
}
std::size_t members(const ShadowBlur& v) {
  [[maybe_unused]] const auto& [sigma, offset, color, expandPx] = v;
  return 4;
}
std::size_t members(const GroupParams& v) {
  [[maybe_unused]] const auto& [opacity, transform, bounds, isolate, blend, clip, clipRadius, backdropBlur, backdropFlat, lens, glassContainer, shadow, contentBlur, fade, semantic] =
    v;
  return 15;
}
std::size_t members(const Group& v) {
  [[maybe_unused]] const auto& [params, shapes, children, order] = v;
  return 4;
}
std::size_t members(const FillRect& v) {
  [[maybe_unused]] const auto& [rect, matter] = v;
  return 2;
}
std::size_t members(const FillRounded& v) {
  [[maybe_unused]] const auto& [rect, radius, matter] = v;
  return 3;
}
std::size_t members(const FillChamfer& v) {
  [[maybe_unused]] const auto& [rect, cut, matter] = v;
  return 3;
}
std::size_t members(const Stroke& v) {
  [[maybe_unused]] const auto& [rect, radius, width, matter] = v;
  return 4;
}
std::size_t members(const StrokeChamfer& v) {
  [[maybe_unused]] const auto& [rect, cut, width, matter] = v;
  return 4;
}
std::size_t members(const Arc& v) {
  [[maybe_unused]] const auto& [center, radius, thickness, startDeg, sweepDeg, matter] = v;
  return 6;
}
std::size_t members(const Polyline& v) {
  [[maybe_unused]] const auto& [points, width, dotPitch, matter] = v;
  return 4;
}
std::size_t members(const Blit& v) {
  [[maybe_unused]] const auto& [rect, matter] = v;
  return 2;
}
std::size_t members(const GlyphQuad& v) {
  [[maybe_unused]] const auto& [dest, uv] = v;
  return 2;
}
std::size_t members(const GlyphRun& v) {
  [[maybe_unused]] const auto& [origin, sizePx, color, imageId, glyphs] = v;
  return 5;
}
std::size_t members(const SlotHole& v) {
  [[maybe_unused]] const auto& [rect, id] = v;
  return 2;
}

template <class T>
struct Change {
  std::string name;
  std::function<void(T&)> apply;
};

template <class T>
using Changes = std::vector<Change<T>>;

template <class T>
struct Field {
  const char* name;
  Changes<T> changes;
};

// The changes of an inner value, applied through get.
template <class Outer, class Inner, class Get>
Changes<Outer> through(Get get, const Changes<Inner>& inner) {
  Changes<Outer> out;
  for (const Change<Inner>& c : inner) {
    out.push_back({c.name, [get, apply = c.apply](Outer& o) { apply(get(o)); }});
  }
  return out;
}

template <class Outer, class Inner>
Changes<Outer> at(Inner Outer::*member, const Changes<Inner>& inner) {
  return through<Outer>([member](Outer& o) -> Inner& { return o.*member; }, inner);
}

template <class T>
Changes<T> join(std::vector<Changes<T>> parts) {
  Changes<T> out;
  for (Changes<T>& p : parts) {
    for (Change<T>& c : p) {
      out.push_back(std::move(c));
    }
  }
  return out;
}

// Lists a type's changes by field and checks that every member is listed.
template <class T>
Changes<T> fields(const char* type, const std::vector<Field<T>>& table) {
  expect(table.size() == members(T{}), std::string(type) + ": every member needs a row");
  Changes<T> out;
  for (const Field<T>& f : table) {
    expect(!f.changes.empty(), std::string(type) + "." + f.name + " has no change");
    for (const Change<T>& c : f.changes) {
      out.push_back(
        {std::string(type) + "." + f.name + (c.name.empty() ? "" : "/" + c.name), c.apply}
      );
    }
  }
  return out;
}

Changes<float> number() {
  return {{"", [](float& v) { v += 7.f; }}};
}
Changes<int> count() {
  return {{"", [](int& v) { v += 1; }}};
}
Changes<std::uint32_t> id() {
  return {{"", [](std::uint32_t& v) { v += 1; }}};
}
Changes<bool> flag() {
  return {{"", [](bool& v) { v = !v; }}};
}
template <class E>
Changes<E> to(E value) {
  return {{"", [value](E& v) { v = value; }}};
}
template <class T>
Changes<std::optional<T>> optional(const Changes<T>& inner) {
  Changes<std::optional<T>> out =
    through<std::optional<T>>([](std::optional<T>& o) -> T& { return *o; }, inner);
  out.push_back({"absent", [](std::optional<T>& o) { o.reset(); }});
  return out;
}

Changes<Vec2> vec2() {
  return fields<Vec2>("Vec2", {{"x", at(&Vec2::x, number())}, {"y", at(&Vec2::y, number())}});
}
Changes<Rect> rect() {
  return fields<Rect>(
    "Rect", {{"origin", at(&Rect::origin, vec2())}, {"size", at(&Rect::size, vec2())}}
  );
}
Changes<Mat4> mat4() {
  Changes<float[16]> entries;
  for (int i = 0; i < 16; ++i) {
    entries.push_back({std::to_string(i), [i](float(&m)[16]) { m[i] += 0.25f; }});
  }
  return fields<Mat4>("Mat4", {{"m", at(&Mat4::m, entries)}});
}
Changes<Color> color() { return fields<Color>("Color", {{"rgba", at(&Color::rgba, id())}}); }
Changes<Radius> radius() {
  return fields<Radius>(
    "Radius",
    {{"lt", at(&Radius::lt, number())},
     {"rt", at(&Radius::rt, number())},
     {"lb", at(&Radius::lb, number())},
     {"rb", at(&Radius::rb, number())}}
  );
}
Changes<Fade> fade() {
  return fields<Fade>(
    "Fade",
    {{"from", at(&Fade::from, vec2())},
     {"to", at(&Fade::to, vec2())},
     {"fromAlpha", at(&Fade::fromAlpha, number())},
     {"toAlpha", at(&Fade::toAlpha, number())}}
  );
}
Changes<GradientStop> stop() {
  return fields<GradientStop>(
    "GradientStop",
    {{"offset", at(&GradientStop::offset, number())}, {"color", at(&GradientStop::color, color())}}
  );
}

// A two-stop linear gradient, so every Matter field is one the hash reads.
Matter baseMatter() {
  const GradientStop stops[2] = {{0.f, Color{0x102030ffu}}, {1.f, Color{0x405060ffu}}};
  Matter m = Matter::linearGradient({10.f, 10.f}, {40.f, 30.f}, stops, 2);
  m.imageId = 3;
  m.uv = Rect{{0.25f, 0.25f}, {0.5f, 0.5f}};
  m.gradientRadius = 5.f;
  return m;
}

Changes<Matter> matter() {
  Changes<Matter> stops;
  for (int i = 0; i < 2; ++i) {
    for (const Change<GradientStop>& c : stop()) {
      stops.push_back({std::to_string(i) + "/" + c.name, [i, apply = c.apply](Matter& m) {
                         apply(m.gradientStops[i]);
                       }});
    }
  }
  return fields<Matter>(
    "Matter",
    {{"kind", at(&Matter::kind, to(MatterKind::Sampled))},
     {"color", at(&Matter::color, color())},
     {"imageId", at(&Matter::imageId, id())},
     {"uv", at(&Matter::uv, rect())},
     {"gradientKind", at(&Matter::gradientKind, to(GradientKind::Radial))},
     {"gradientP0", at(&Matter::gradientP0, vec2())},
     {"gradientP1", at(&Matter::gradientP1, vec2())},
     {"gradientRadius", at(&Matter::gradientRadius, number())},
     {"gradientStopCount", at(&Matter::gradientStopCount, count())},
     {"gradientStops", stops}}
  );
}

// Water with ripples and a moving spring swell, so time and every motion
// knob change what is drawn.
Lens baseLens() {
  Lens g = Lens::water();
  g.rippleAmp = 0.5f;
  g.timeSec = 0.3f;
  g.motion = LensMotion{2.f, 0.5f, 0.5f, LensMotionCurve::Spring, 0.2f};
  return g;
}

Changes<LensMotion> motion() {
  return fields<LensMotion>(
    "LensMotion",
    {{"period", at(&LensMotion::period, number())},
     {"travel", at(&LensMotion::travel, number())},
     {"moveShare", at(&LensMotion::moveShare, number())},
     {"curve", at(&LensMotion::curve, to(LensMotionCurve::Smooth))},
     {"bounce", at(&LensMotion::bounce, number())}}
  );
}

Changes<Lens> lens() {
  return fields<Lens>(
    "Lens",
    {{"variant", at(&Lens::variant, to(LensVariant::Regular))},
     {"material", at(&Lens::material, to(LensMaterial::LiquidMetal))},
     {"tint", at(&Lens::tint, color())},
     {"interactive", at(&Lens::interactive, flag())},
     {"ior", at(&Lens::ior, number())},
     {"thicknessPx", at(&Lens::thicknessPx, number())},
     {"mergeKPx", at(&Lens::mergeKPx, number())},
     {"refDistance", at(&Lens::refDistance, number())},
     {"dispersion", at(&Lens::dispersion, number())},
     {"flatten", at(&Lens::flatten, flag())},
     {"edge", at(&Lens::edge, to(LensEdge::Bottom))},
     {"transmit", at(&Lens::transmit, number())},
     {"rippleAmp", at(&Lens::rippleAmp, number())},
     {"timeSec", at(&Lens::timeSec, number())},
     {"envSoft", at(&Lens::envSoft, number())},
     {"absorbK", at(&Lens::absorbK, number())},
     {"swellAmp", at(&Lens::swellAmp, number())},
     {"swellScale", at(&Lens::swellScale, vec2())},
     {"motion", at(&Lens::motion, motion())},
     {"envLight", at(&Lens::envLight, number())}}
  );
}

Changes<ShadowBlur> shadow() {
  return fields<ShadowBlur>(
    "ShadowBlur",
    {{"sigma", at(&ShadowBlur::sigma, number())},
     {"offset", at(&ShadowBlur::offset, vec2())},
     {"color", at(&ShadowBlur::color, color())},
     {"expandPx", at(&ShadowBlur::expandPx, number())}}
  );
}

// Blur sigmas start at 8 so +7 crosses into the next snapped size.
GroupParams baseParams() {
  GroupParams p;
  p.opacity = 0.8f;
  p.transform = Mat4::translate(5.f, 6.f);
  p.bounds = Rect{{2.f, 3.f}, {50.f, 60.f}};
  p.clip = Rect{{1.f, 1.f}, {80.f, 80.f}};
  p.clipRadius = Radius(2.f, 3.f, 4.f, 5.f);
  p.backdropBlur = 8.f;
  p.lens = baseLens();
  p.shadow = ShadowBlur{8.f, {1.f, 2.f}, Color{0x00000080u}, 1.f};
  p.contentBlur = 8.f;
  p.fade = Fade{{0.f, 0.f}, {0.f, 40.f}, 1.f, 0.f};
  p.semantic = 4;
  return p;
}

Changes<GroupParams> params() {
  return fields<GroupParams>(
    "GroupParams",
    {{"opacity", at(&GroupParams::opacity, number())},
     {"transform", at(&GroupParams::transform, mat4())},
     {"bounds", at(&GroupParams::bounds, rect())},
     {"isolate", at(&GroupParams::isolate, flag())},
     {"blend", at(&GroupParams::blend, to(Blend::Plus))},
     {"clip", at(&GroupParams::clip, rect())},
     {"clipRadius", at(&GroupParams::clipRadius, radius())},
     {"backdropBlur", at(&GroupParams::backdropBlur, number())},
     {"backdropFlat", at(&GroupParams::backdropFlat, flag())},
     {"lens", at(&GroupParams::lens, optional(lens()))},
     {"glassContainer", at(&GroupParams::glassContainer, flag())},
     {"shadow", at(&GroupParams::shadow, optional(shadow()))},
     {"contentBlur", at(&GroupParams::contentBlur, number())},
     {"fade", at(&GroupParams::fade, optional(fade()))},
     {"semantic", at(&GroupParams::semantic, id())}}
  );
}

const Rect kRect{{10.f, 12.f}, {40.f, 30.f}};

Changes<Group> group() {
  return fields<Group>(
    "Group",
    {{"params", at(&Group::params, params())},
     {"shapes",
      {{"added", [](Group& g) { g.shapes.push_back(FillRect{kRect, Matter::solid(Color{})}); }}}},
     {"children", {{"added", [](Group& g) { g.children.push_back(std::make_unique<Group>()); }}}},
     {"order",
      {{"child first", [](Group& g) { g.order = {{GroupItem::Child, 0}, {GroupItem::Shape, 0}}; }}}}
    }
  );
}

template <class T>
Changes<std::vector<T>> elements(std::size_t n, const Changes<T>& each, T added) {
  Changes<std::vector<T>> out;
  for (std::size_t i = 0; i < n; ++i) {
    for (const Change<T>& c : each) {
      out.push_back({std::to_string(i) + "/" + c.name, [i, apply = c.apply](std::vector<T>& v) {
                       apply(v[i]);
                     }});
    }
  }
  out.push_back({"added", [added](std::vector<T>& v) { v.push_back(added); }});
  return out;
}

struct ShapeCase {
  Shape base;
  Changes<Shape> changes;
};

template <class S>
ShapeCase shapeCase(const char* type, S base, const std::vector<Field<S>>& table) {
  return {base, through<Shape>([](Shape& s) -> S& { return std::get<S>(s); }, fields(type, table))};
}

std::vector<ShapeCase> shapeCases() {
  const Matter m = baseMatter();
  const Radius r(2.f, 3.f, 4.f, 5.f);
  const GlyphQuad quad{Rect{{10.f, 20.f}, {8.f, 10.f}}, Rect{{0.1f, 0.2f}, {0.05f, 0.06f}}};
  std::vector<ShapeCase> cases;
  cases.push_back(shapeCase<FillRect>(
    "FillRect",
    {kRect, m},
    {{"rect", at(&FillRect::rect, rect())}, {"matter", at(&FillRect::matter, matter())}}
  ));
  cases.push_back(shapeCase<FillRounded>(
    "FillRounded",
    {kRect, r, m},
    {{"rect", at(&FillRounded::rect, rect())},
     {"radius", at(&FillRounded::radius, radius())},
     {"matter", at(&FillRounded::matter, matter())}}
  ));
  cases.push_back(shapeCase<FillChamfer>(
    "FillChamfer",
    {kRect, 4.f, m},
    {{"rect", at(&FillChamfer::rect, rect())},
     {"cut", at(&FillChamfer::cut, number())},
     {"matter", at(&FillChamfer::matter, matter())}}
  ));
  cases.push_back(shapeCase<Stroke>(
    "Stroke",
    {kRect, r, 2.f, m},
    {{"rect", at(&Stroke::rect, rect())},
     {"radius", at(&Stroke::radius, radius())},
     {"width", at(&Stroke::width, number())},
     {"matter", at(&Stroke::matter, matter())}}
  ));
  cases.push_back(shapeCase<StrokeChamfer>(
    "StrokeChamfer",
    {kRect, 4.f, 2.f, m},
    {{"rect", at(&StrokeChamfer::rect, rect())},
     {"cut", at(&StrokeChamfer::cut, number())},
     {"width", at(&StrokeChamfer::width, number())},
     {"matter", at(&StrokeChamfer::matter, matter())}}
  ));
  cases.push_back(shapeCase<Arc>(
    "Arc",
    {{50.f, 50.f}, 20.f, 3.f, 10.f, 90.f, m},
    {{"center", at(&Arc::center, vec2())},
     {"radius", at(&Arc::radius, number())},
     {"thickness", at(&Arc::thickness, number())},
     {"startDeg", at(&Arc::startDeg, number())},
     {"sweepDeg", at(&Arc::sweepDeg, number())},
     {"matter", at(&Arc::matter, matter())}}
  ));
  cases.push_back(shapeCase<Polyline>(
    "Polyline",
    {{{10.f, 10.f}, {30.f, 40.f}, {60.f, 20.f}}, 2.f, 3.f, m},
    {{"points", at(&Polyline::points, elements(3, vec2(), Vec2{70.f, 70.f}))},
     {"width", at(&Polyline::width, number())},
     {"dotPitch", at(&Polyline::dotPitch, number())},
     {"matter", at(&Polyline::matter, matter())}}
  ));
  cases.push_back(shapeCase<Blit>(
    "Blit", {kRect, m}, {{"rect", at(&Blit::rect, rect())}, {"matter", at(&Blit::matter, matter())}}
  ));
  const Changes<GlyphQuad> glyph = fields<GlyphQuad>(
    "GlyphQuad", {{"dest", at(&GlyphQuad::dest, rect())}, {"uv", at(&GlyphQuad::uv, rect())}}
  );
  cases.push_back(shapeCase<GlyphRun>(
    "GlyphRun",
    {{10.f, 20.f}, 16.f, Color{0x202020ffu}, 5, {quad, quad}},
    {{"origin", at(&GlyphRun::origin, vec2())},
     {"sizePx", at(&GlyphRun::sizePx, number())},
     {"color", at(&GlyphRun::color, color())},
     {"imageId", at(&GlyphRun::imageId, id())},
     {"glyphs", at(&GlyphRun::glyphs, elements(2, glyph, quad))}}
  ));
  cases.push_back(shapeCase<SlotHole>(
    "SlotHole", {kRect, 9}, {{"rect", at(&SlotHole::rect, rect())}, {"id", at(&SlotHole::id, id())}}
  ));
  return cases;
}

struct Key {
  std::uint64_t hash = 0;
  Vec2 origin{};
  bool operator==(const Key& o) const {
    return hash == o.hash && origin.x == o.origin.x && origin.y == o.origin.y;
  }
};

Key keyOf(const Scene& scene) {
  Key k;
  k.hash = hashSceneStructure(scene, 1.f, &k.origin);
  return k;
}

// The root holds an anchor at the window origin, so positions below it
// hash relative to a fixed origin. depth 0 is the root, which hashes
// window-relative content; deeper levels hash raw values.
Group& subjectAt(Scene& scene, int depth) {
  scene.logicalSize = {200.f, 200.f};
  scene.root.shapes.push_back(FillRect{Rect{{0.f, 0.f}, {1.f, 1.f}}, Matter::solid(Color{})});
  Group* g = &scene.root;
  for (int i = 0; i < depth; ++i) {
    g->children.push_back(std::make_unique<Group>());
    g = g->children.back().get();
  }
  return *g;
}

void shapeKeys(int depth) {
  const std::vector<ShapeCase> cases = shapeCases();
  expect(cases.size() == kShapeKinds, "every Shape alternative needs a case");
  for (const ShapeCase& c : cases) {
    const auto build = [&](const Change<Shape>* change) {
      Scene scene;
      Shape s = c.base;
      if (change) {
        change->apply(s);
      }
      subjectAt(scene, depth).shapes.push_back(std::move(s));
      return keyOf(scene);
    };
    const Key base = build(nullptr);
    for (const Change<Shape>& change : c.changes) {
      expect(!(build(&change) == base), "depth " + std::to_string(depth) + ": " + change.name);
    }
  }
}

void groupKeys(int depth) {
  const auto build = [&](const Change<Group>* change) {
    Scene scene;
    Group& g = subjectAt(scene, depth);
    g.params = baseParams();
    g.shapes.push_back(FillRect{kRect, Matter::solid(Color{0x808080ffu})});
    g.children.push_back(std::make_unique<Group>());
    g.children.back()->shapes.push_back(FillRect{kRect, Matter::solid(Color{0x404040ffu})});
    if (change) {
      change->apply(g);
    }
    return keyOf(scene);
  };
  const Key base = build(nullptr);
  for (const Change<Group>& change : group()) {
    expect(!(build(&change) == base), "depth " + std::to_string(depth) + ": " + change.name);
  }
}

// Lens fields merge's lens match ignores today: markers differing only in
// these fuse and shade with the first marker's lens.
const std::vector<std::string> kFusesAcross = {
  "material",
  "edge",
  "transmit",
  "rippleAmp",
  "timeSec",
  "envSoft",
  "absorbK",
  "swellAmp",
  "swellScale",
  "motion",
  "envLight",
};

// "Lens.swellScale/Vec2.x" -> "swellScale".
std::string lensField(const std::string& change) {
  const std::size_t dot = change.find('.');
  const std::size_t end = change.find('/', dot);
  return change.substr(dot + 1, end == std::string::npos ? std::string::npos : end - dot - 1);
}

// Two adjacent slot-tag markers: empty leaf glass groups with bounds.
bool fuses(const Lens& a, const Lens& b) {
  Group root;
  float x = 0.f;
  for (const Lens* l : {&a, &b}) {
    auto marker = std::make_unique<Group>();
    marker->params.lens = *l;
    marker->params.bounds = Rect{{x, 10.f}, {40.f, 20.f}};
    root.order.push_back({GroupItem::Child, static_cast<std::uint32_t>(root.children.size())});
    root.children.push_back(std::move(marker));
    x += 50.f;
  }
  const Group merged = merge(std::move(root));
  return merged.children.size() == 1 && merged.children[0]->params.glassContainer;
}

void lensFusion() {
  const Lens base = baseLens();
  expect(fuses(base, base), "glass markers with one lens fuse");
  for (const Change<Lens>& change : lens()) {
    Lens other = base;
    change.apply(other);
    const std::string field = lensField(change.name);
    const bool ignored =
      std::find(kFusesAcross.begin(), kFusesAcross.end(), field) != kFusesAcross.end();
    expect(fuses(base, other) == ignored, "glass fusion: " + change.name);
  }
}

}  // namespace

int main() {
  lensFusion();
  for (int depth : {0, 2}) {
    shapeKeys(depth);
  }
  for (int depth : {1, 2}) {
    groupKeys(depth);
  }
  if (failures) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "hash_fields_test: ok\n";
  return 0;
}
