#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include "glim/toolkit/Place.h"
#include "glim/toolkit/Toolkit.h"
#include "glim/toolkit/elements/TextField.h"

namespace glim {
namespace toolkit {

namespace {

struct FocusedBox {
  const Block* block;
  Box box;
  std::vector<int> path;
  detail::PlaneMap toNode;
};

void collectFocus(const Block& b, const Box& box, const Engine& e, std::vector<FocusedBox>& out) {
  detail::PlaneStack planes;
  walk(
    b,
    box,
    e,
    [&](const Block& n, const Box& bx, const Engine&) -> bool {
      planes.enter(n, bx);
      if (n.has<InertTag>()) return false;
      if (canHandle(n)) out.push_back({&n, bx, detail::AutoCtx::path(), planes.toNode()});
      return walkHasChildren(n);
    },
    [&](const Block&, const Box&, const Engine&) { planes.exit(); }
  );
}

}  // namespace

std::vector<const Block*> focusables(const Block& root, const Box& box, const Engine& e) {
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  std::vector<const Block*> out;
  for (const auto& f : found) out.push_back(f.block);
  return out;
}

Box focusBox(const Block& root, const Box& box, int index, const Engine& e) {
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  if (index < 0 || static_cast<std::size_t>(index) >= found.size()) return {0, 0, 0, 0};
  return found[static_cast<std::size_t>(index)].box;
}

// The focusable nearest the hit on its path: the target itself or its
// closest focusable ancestor, found last in walk order.
int focusAt(const Block& root, const Box& box, float x, float y, const Engine& e) {
  const HitAt hit = hitWithBox(root, box, x, y, e);
  if (!hit.node) return -1;
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  int at = -1;
  for (std::size_t i = 0; i < found.size(); ++i) {
    if (detail::onPath(found[i].path, hit.path)) at = static_cast<int>(i);
  }
  return at;
}

bool dispatchCaptured(
  const Block& root, const Box& box, int index, const Event& ev, const Engine& e
) {
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  if (index < 0 || static_cast<std::size_t>(index) >= found.size()) return false;
  const FocusedBox& f = found[static_cast<std::size_t>(index)];
  detail::AutoHandle h(e.store ? &e.store->get() : nullptr, f.path);
  // Return is routing, not consumption: routed-but-ignored moves must not read as stale.
  detail::handleIn(*f.block, f.box, f.toNode, ev);
  return true;
}

namespace {

struct KeyAt {
  std::vector<int> path;
  OnKey fn;
};

// The onKey handlers from the node at `target` up to the root, nearest
// first; with no target, the root's alone.
std::vector<KeyAt> keysOnPath(
  const Block& root, const Box& box, const Engine& e, const std::vector<int>* target
) {
  std::vector<KeyAt> out;
  bool atRoot = true;
  walk(
    root,
    box,
    e,
    [&](const Block& n, const Box&, const Engine&) -> bool {
      const std::vector<int>& path = detail::AutoCtx::path();
      const bool root = std::exchange(atRoot, false);
      if (target ? !detail::onPath(path, *target) : !root) return false;
      if (auto k = n.tag<KeyTag>(); k && k->get().fn) out.push_back({path, k->get().fn});
      return target != nullptr;
    },
    [](const Block&, const Box&, const Engine&) {}
  );
  std::reverse(out.begin(), out.end());
  return out;
}

KeyResult bubble(const std::vector<KeyAt>& handlers, Key key, const Engine& e) {
  KeyResult result = KeyResult::Pass;
  for (const KeyAt& k : handlers) {
    detail::AutoHandle h(e.store ? &e.store->get() : nullptr, k.path);
    const KeyResult r = k.fn(KeyPress{key});
    if (r == KeyResult::Consumed) return r;
    if (r == KeyResult::Seen) result = r;
  }
  return result;
}

std::optional<FocusDir> navigation(Key key) {
  switch (key) {
    case Key::Left:
      return FocusDir::Left;
    case Key::Right:
      return FocusDir::Right;
    case Key::Up:
      return FocusDir::Up;
    case Key::Down:
      return FocusDir::Down;
    case Key::Next:
      return FocusDir::Next;
    case Key::Prev:
      return FocusDir::Prev;
    default:
      return std::nullopt;
  }
}

}  // namespace

KeyDelivery deliverKey(const Block& root, const Box& box, int current, Key key, const Engine& e) {
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  const int n = static_cast<int>(found.size());
  const std::optional<FocusDir> dir = navigation(key);
  if (key != Key::Activate && (current < 0 || n == 0)) {
    const KeyResult result = bubble(keysOnPath(root, box, e, nullptr), key, e);
    if (n == 0) return {0, result};
    if (result != KeyResult::Pass || !dir) return {current, result};
    // Tab from nothing lands on first item (Shift+Tab on last).
    return {key == Key::Prev ? n - 1 : 0, result};
  }
  if (n == 0) return {0, KeyResult::Pass};
  const int i = current < 0 ? 0 : (current >= n ? n - 1 : current);
  const FocusedBox& f = found[static_cast<std::size_t>(i)];
  {
    detail::AutoHandle h(e.store ? &e.store->get() : nullptr, f.path);
    if (key == Key::Activate) {
      const bool took = handle(*f.block, Event::borrow(Activate{}));
      return {i, took ? KeyResult::Consumed : KeyResult::Pass};
    }
    if (handle(*f.block, Event::borrow(KeyPress{key}))) return {i, KeyResult::Consumed};
  }
  const KeyResult result = bubble(keysOnPath(root, box, e, &f.path), key, e);
  if (result != KeyResult::Pass || !dir) return {i, result};
  return {moveFocus(root, box, i, *dir, e), result};
}

namespace {

// Probes one focusable for a text field; the caret comes from its geometry,
// laid out in the field's own space and mapped to the window, where it paints.
std::optional<TextFocus> probeText(const FocusedBox& f, const Engine& e) {
  TextFocus found;
  found.field = {0, 0, 0, 0};
  detail::AutoHandle h(e.store ? &e.store->get() : nullptr, f.path);
  detail::handleIn(*f.block, f.box, f.toNode, Event::borrow(TextProbe{&found}));
  if (found.field.w <= 0) return std::nullopt;
  found.caret =
    detail::windowBox(f.toNode, FieldGeometry::caret(found.field, found.edit, found.rules, e));
  found.stops = FieldGeometry::stops(found.field, found.edit, found.rules, e);
  const detail::PlaneMap toWindow = f.toNode.inverse();
  const float midY = found.field.y + found.field.h / 2;
  for (TextStop& stop : found.stops) stop.x = toWindow.apply(stop.x, midY).first;
  found.field = detail::windowBox(f.toNode, found.field);
  return found;
}

}  // namespace

std::optional<TextFocus> textFocusAt(
  const Block& root, const Box& box, int index, const Engine& e
) {
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  if (index < 0 || static_cast<std::size_t>(index) >= found.size()) return std::nullopt;
  return probeText(found[static_cast<std::size_t>(index)], e);
}

bool deliverText(
  const Block& root, const Box& box, int index, const TextChange& change, const Engine& e
) {
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  if (index < 0 || static_cast<std::size_t>(index) >= found.size()) return false;
  const FocusedBox& f = found[static_cast<std::size_t>(index)];
  if (!probeText(f, e)) return false;
  detail::AutoHandle h(e.store ? &e.store->get() : nullptr, f.path);
  detail::handleIn(*f.block, f.box, f.toNode, Event::borrow(TextInput{&change}));
  return true;
}

Box focusRingBox(const Block& root, const Box& box, int index, float pad, const Engine& e) {
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  if (index < 0 || static_cast<std::size_t>(index) >= found.size()) return {0, 0, 0, 0};
  const FocusedBox& f = found[static_cast<std::size_t>(index)];
  const Box b = detail::windowBox(f.toNode, f.box);
  return {b.x - pad, b.y - pad, b.w + 2 * pad, b.h + 2 * pad};
}

int moveFocus(const Block& root, const Box& box, int current, FocusDir dir, const Engine& e) {
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  if (found.empty()) return 0;
  int n = static_cast<int>(found.size());
  if (current < 0) current = 0;
  if (current >= n) current = n - 1;
  if (dir == FocusDir::Next) return current + 1 < n ? current + 1 : current;
  if (dir == FocusDir::Prev) return current > 0 ? current - 1 : current;
  auto center = [](const FocusedBox& f) -> std::pair<float, float> {
    const Box b = detail::windowBox(f.toNode, f.box);
    return {b.x + b.w * 0.5f, b.y + b.h * 0.5f};
  };
  auto [cx, cy] = center(found[static_cast<std::size_t>(current)]);
  int best = current;
  float bestScore = 0;
  bool hasBest = false;
  for (int i = 0; i < n; ++i) {
    if (i == current) continue;
    auto [x, y] = center(found[static_cast<std::size_t>(i)]);
    float dx = x - cx, dy = y - cy;
    bool beyond = false;
    float primary = 0, secondary = 0;
    switch (dir) {
      case FocusDir::Right:
        beyond = dx > 0.5f;
        primary = dx;
        secondary = std::fabs(dy);
        break;
      case FocusDir::Left:
        beyond = dx < -0.5f;
        primary = -dx;
        secondary = std::fabs(dy);
        break;
      case FocusDir::Down:
        beyond = dy > 0.5f;
        primary = dy;
        secondary = std::fabs(dx);
        break;
      case FocusDir::Up:
        beyond = dy < -0.5f;
        primary = -dy;
        secondary = std::fabs(dx);
        break;
      default:
        break;
    }
    if (!beyond) continue;
    float score = primary + 4.0f * secondary;
    if (!hasBest || score < bestScore) {
      hasBest = true;
      bestScore = score;
      best = i;
    }
  }
  return best;
}

}  // namespace toolkit
}  // namespace glim
