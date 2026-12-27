#include "glim/toolkit/Walk.h"

#include <cstddef>
#include <type_traits>
#include <typeinfo>
#include <variant>
#include <vector>

namespace glim {
namespace toolkit {

std::optional<std::reference_wrapper<const std::string>> semanticOf(const Block& b) {
  if (auto c = b.get<Custom>()) {
    if (auto s = c->get().semanticPtr()) return s;
    return std::nullopt;
  }
  return std::visit([](const auto& x) { return elementSemanticPtr(x); }, b.v);
}

A11yTraits a11yOf(const Block& b) {
  if (auto c = b.get<Custom>()) return c->get().a11y();
  return std::visit(
    [](const auto& x) {
      using T = std::decay_t<decltype(x)>;
      if constexpr (provides_a11y<T>::value) return elementA11y(x);
      return A11yTraits{};
    },
    b.v
  );
}

A11yExport a11yExportOf(const Block& b) {
  if (auto c = b.get<Custom>()) return c->get().a11yExport();
  return std::visit(
    [](const auto& x) {
      using T = std::decay_t<decltype(x)>;
      if constexpr (has_a11y_export<T>::value) return x.a11yExport();
      return A11yExport{};
    },
    b.v
  );
}

void describeSelf(const Block& b, const Box& box, Rec& r, const Engine& e) {
  std::size_t base = r.entries.size();
  std::visit([&](const auto& x) { recordOf(x, box, r, e); }, b.v);
  if (auto s = semanticOf(b)) {
    for (std::size_t i = base; i < r.entries.size(); ++i) {
      if (r.entries[i].mark.empty()) r.entries[i].mark = s->get();
    }
  }
}

bool walkHasChildren(const Block& b) {
  if (auto c = b.get<Custom>()) return c->get().childCount() > 0;
  bool found = false;
  std::visit(
    [&](const auto& el) {
      using T = std::decay_t<decltype(el)>;
      if constexpr (has_children<T>::value) found = true;
    },
    b.v
  );
  return found;
}

bool canHandle(const Block& b) {
  if (auto c = b.get<Custom>()) return c->get().handles();
  bool found = false;
  std::visit(
    [&](const auto& el) {
      using T = std::decay_t<decltype(el)>;
      if constexpr (has_handle<T>::value || has_handle_at<T>::value) found = true;
    },
    b.v
  );
  return found;
}

bool clipsChildren(const Block& b) {
  if (b.has<ClipTag>()) return true;
  if (auto c = b.get<Custom>()) return c->get().clipsChildren();
  bool found = false;
  std::visit(
    [&](const auto& el) {
      using T = std::decay_t<decltype(el)>;
      if constexpr (has_clip_flag<T>::value) found = true;
    },
    b.v
  );
  return found;
}

namespace {

// Unmarked ops borrow the node id; pixels ignore marks.
struct MarkFrame {
  AnySink* inner = nullptr;
  std::optional<std::reference_wrapper<const std::string>> mark;

  const std::string& markOf(const std::string& m) const {
    return (m.empty() && mark && !mark->get().empty()) ? mark->get() : m;
  }
  void fill(const Box& b, std::uint32_t rgba, const std::string& m) {
    inner->fill(b, rgba, markOf(m));
  }
  void fillRounded(const Box& b, int radius, std::uint32_t rgba, const std::string& m) {
    inner->fillRounded(b, radius, rgba, markOf(m));
  }
  void fillGradient(
    const Box& b, int radius, std::uint32_t top, std::uint32_t bottom, const std::string& m
  ) {
    inner->fillGradient(b, radius, top, bottom, markOf(m));
  }
  void fillRadial(
    const Box& b, int radius, std::uint32_t center, std::uint32_t edge, const std::string& m
  ) {
    inner->fillRadial(b, radius, center, edge, markOf(m));
  }
  void fillChamfer(const Box& b, float cut, std::uint32_t rgba, const std::string& m) {
    inner->fillChamfer(b, cut, rgba, markOf(m));
  }
  void strokeChamfer(
    const Box& b, float cut, float width, std::uint32_t rgba, const std::string& m
  ) {
    inner->strokeChamfer(b, cut, width, rgba, markOf(m));
  }
  void stroke(const Box& b, int radius, float width, std::uint32_t rgba, const std::string& m) {
    inner->stroke(b, radius, width, rgba, markOf(m));
  }
  void arc(
    float cx,
    float cy,
    float radius,
    float thickness,
    float startDeg,
    float sweepDeg,
    std::uint32_t rgba,
    const std::string& m
  ) {
    inner->arc(cx, cy, radius, thickness, startDeg, sweepDeg, rgba, markOf(m));
  }
  void polyline(
    const float* xy,
    std::size_t n,
    float width,
    float dotPitch,
    std::uint32_t rgba,
    const std::string& m
  ) {
    inner->polyline(xy, n, width, dotPitch, rgba, markOf(m));
  }
  void text(
    float x, float y, const std::string& str, std::uint32_t rgba, float size, const std::string& m
  ) {
    inner->text(x, y, str, rgba, size, markOf(m));
  }
  void textStyled(
    float x,
    float y,
    const std::string& str,
    std::uint32_t rgba,
    float size,
    float condense,
    float weight,
    const std::string& m
  ) {
    inner->textStyled(x, y, str, rgba, size, condense, weight, markOf(m));
  }
  void image(const Box& b, std::uint32_t id, bool foreign, const std::string& m) {
    inner->image(b, id, foreign, markOf(m));
  }
  void pushGlass(
    const Box& b,
    int radius,
    std::uint8_t edge,
    std::uint32_t tint,
    std::uint8_t material,
    bool merge = true
  ) {
    inner->pushGlass(b, radius, edge, tint, material, merge);
  }
  void pushClip(const Box& b) { inner->pushClip(b); }
  void pushBlend(BlendMode m) { inner->pushBlend(m); }
  void pushOpacity(float opacity) { inner->pushOpacity(opacity); }
  void pushTransform(const Mat4& m) { inner->pushTransform(m); }
  void pushFade(const Fade& f) { inner->pushFade(f); }
  void pushBlur(float sigma) { inner->pushBlur(sigma); }
  void pushBackdrop(const Box& b, int radius, float blur) { inner->pushBackdrop(b, radius, blur); }
  void pushShadow(
    float sigma, float ox, float oy, std::uint32_t color, float expand, float opacity = 1.f
  ) {
    inner->pushShadow(sigma, ox, oy, color, expand, opacity);
  }
  void pop() { inner->pop(); }
  void slot(const Box& b, std::uint32_t id) { inner->slot(b, id); }
};

AnySink markSink(
  AnySink& inner, std::optional<std::reference_wrapper<const std::string>> mark, MarkFrame& frame
) {
  frame.inner = &inner;
  frame.mark = mark;
  AnySink a;
  a.sink = &frame;
  a.feed = inner.feed;
  a.layer = inner.layer;
  // Entries go through the inner sink's own feed.
  a.entryFn = [](void* s, void*, const Rec::Entry& en) {
    const auto* fr = static_cast<const MarkFrame*>(s);
    if (en.mark.empty() && fr->mark && !fr->mark->get().empty()) {
      Rec::Entry patched = en;
      patched.mark = fr->mark->get();
      fr->inner->entry(patched);
    } else {
      fr->inner->entry(en);
    }
  };
  bindOps<MarkFrame>(a);
  return a;
}

}  // namespace

void paintSelf(const Block& b, const Box& box, AnySink& sink, const Engine& e) {
  auto sem = semanticOf(b);
  AnySink* use = &sink;
  MarkFrame frame;
  AnySink marked;
  if (sem && !sem->get().empty()) {
    marked = markSink(sink, sem, frame);
    use = &marked;
  }
  if (auto c = b.get<Custom>()) {
    if (c->get().paints()) {
      c->get().paint(box, *use, e);
      return;
    }
    Rec tmp;
    c->get().record(box, tmp, e);
    for (const auto& en : tmp.entries) use->entry(en);
    return;
  }
  std::visit(
    [&](const auto& el) {
      using T = std::decay_t<decltype(el)>;
      if constexpr (has_paint<T>::value) {
        el.paint(box, *use, e);
      } else if constexpr (has_record<T>::value) {
        Rec tmp;
        recordOf(el, box, tmp, e);
        for (const auto& en : tmp.entries) use->entry(en);
      }
    },
    b.v
  );
}

bool paintsItself(const Block& b) {
  if (auto c = b.get<Custom>()) return c->get().paints();
  bool paints = false;
  std::visit([&](const auto& el) { paints = has_paint<std::decay_t<decltype(el)>>::value; }, b.v);
  return paints;
}

bool claimsHit(const Block& b) {
  if (auto c = b.get<Custom>()) return c->get().claimsHit();
  bool found = false;
  std::visit(
    [&](const auto& el) {
      using T = std::decay_t<decltype(el)>;
      if constexpr (has_inner_box<T>::value) found = true;
    },
    b.v
  );
  return found;
}

bool hitParticipates(const Block& b) {
  if (auto c = b.get<Custom>()) {
    if (c->get().handles() || c->get().paints() || c->get().hasTag(typeid(HoverTag))) return true;
    return c->get().childCount() == 0;
  }
  bool visual = false, handle = false, kids = false;
  std::visit(
    [&](const auto& el) {
      using T = std::decay_t<decltype(el)>;
      if constexpr (has_paint<T>::value) visual = true;
      if constexpr (has_record<T>::value) visual = true;
      if constexpr (has_handle<T>::value || has_handle_at<T>::value) handle = true;
      if constexpr (has_children<T>::value) kids = true;
    },
    b.v
  );
  if (visual || handle) return true;
  return !kids;
}

ThemeScope themeScopeOf(const Block& b) {
  if (auto c = b.get<Custom>()) return c->get().themeScope();
  return std::visit(
    [](const auto& x) -> ThemeScope {
      using T = std::decay_t<decltype(x)>;
      if constexpr (has_theme_entries<T>::value) return x.themeScope();
      return {};
    },
    b.v
  );
}

void detail::walkNodes(const Block& b, const Box& box, const Engine& e, const Visitors& v) {
  detail::AutoGuard g(e.store ? &e.store->get() : nullptr);
  // Push scope, not replace: store/measurer carry through, only theme changes.
  ThemeScope tv = themeScopeOf(b);
  ThemeScope held = tv;
  Env node{&held, &typeid(ThemeScope), e.env};
  Engine scoped = e;
  scoped.env = node;
  const Engine& de = tv.count == 0 ? e : scoped;
  bool descend = v.enter(v.self, b, box, de);
  if (descend) {
    if (auto c = b.get<Custom>()) {
      std::size_t k = 0;
      c->get().visit(box, de, [&](const Block& child, Box cb) {
        detail::PathPush p(static_cast<int>(k++));
        walkNodes(child, cb, de, v);
      });
    } else {
      std::visit(
        [&](const auto& el) {
          using T = std::decay_t<decltype(el)>;
          if constexpr (has_children<T>::value) {
            const std::vector<Box> boxes = childBoxesOf(el, box, de);
            std::size_t i = 0;
            eachChildOf(el, [&](const Block& child) {
              detail::PathPush p(static_cast<int>(i));
              walkNodes(child, boxes[i], de, v);
              ++i;
            });
          }
        },
        b.v
      );
    }
  }
  v.exit(v.self, b, box, de);
}

}  // namespace toolkit
}  // namespace glim
