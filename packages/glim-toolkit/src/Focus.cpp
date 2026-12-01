#include <cmath>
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

// Where the focusable paints in the window: the frame a11y reports.
Box windowBox(const FocusedBox& f) { return detail::mapBox(f.toNode.inverse(), f.box); }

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

int deliverKey(const Block& root, const Box& box, int current, Key key, const Engine& e) {
  std::vector<FocusedBox> found;
  collectFocus(root, box, e, found);
  if (found.empty()) return 0;
  int n = static_cast<int>(found.size());
  // Tab from nothing lands on first item (Shift+Tab on last).
  if (current < 0) {
    if (key == Key::Prev) return n - 1;
    if (key == Key::Next || key == Key::Down || key == Key::Right || key == Key::Up ||
        key == Key::Left)
      return 0;
  }
  int i = current < 0 ? 0 : (current >= n ? n - 1 : current);
  detail::AutoHandle h(
    e.store ? &e.store->get() : nullptr, found[static_cast<std::size_t>(i)].path
  );
  if (key == Key::Activate) {
    handle(*found[static_cast<std::size_t>(i)].block, Event::borrow(Activate{}));
    return i;
  }
  if (handle(*found[static_cast<std::size_t>(i)].block, Event::borrow(KeyPress{key}))) return i;
  switch (key) {
    case Key::Left:
      return moveFocus(root, box, i, FocusDir::Left, e);
    case Key::Right:
      return moveFocus(root, box, i, FocusDir::Right, e);
    case Key::Up:
      return moveFocus(root, box, i, FocusDir::Up, e);
    case Key::Down:
      return moveFocus(root, box, i, FocusDir::Down, e);
    case Key::Next:
      return moveFocus(root, box, i, FocusDir::Next, e);
    case Key::Prev:
      return moveFocus(root, box, i, FocusDir::Prev, e);
    default:
      return i;
  }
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
  const detail::PlaneMap toWindow = f.toNode.inverse();
  found.caret =
    detail::mapBox(toWindow, FieldGeometry::caret(found.field, found.edit, found.rules, e));
  found.stops = FieldGeometry::stops(found.field, found.edit, found.rules, e);
  const float midY = found.field.y + found.field.h / 2;
  for (TextStop& stop : found.stops) stop.x = toWindow.apply(stop.x, midY).first;
  found.field = detail::mapBox(toWindow, found.field);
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
  const Box b = windowBox(f);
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
    const Box b = windowBox(f);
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
