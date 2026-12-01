#pragma once

#include <cstdint>
#include <type_traits>

namespace glim {
namespace toolkit {

// Blurs the node's own paint and its children's (CSS filter: blur). Paint
// draws them into one isolate, blurs it, and composites it where the
// node's enclosing transform puts it.
//
// sigma is in shadow()'s number space: logical px, snapped to the tiers
// 0, 4, 8, 16 and 24 (the Gaussian's own sigma is half the tier). Values
// between tiers land on one, so a tween would hop, not glide: blur does
// not animate. Pointer, focus and a11y ignore it.
//
// A native view (seat()) under blur trips paint's K50 assert: an isolate
// cannot hold the hole a native view shows through.
struct BlurTag {
  float sigma = 0.f;
};

inline BlurTag blur(float sigma) { return {sigma}; }

template <>
struct is_tag<BlurTag> : std::true_type {};

template <>
struct is_slot_tag<BlurTag> : std::true_type {};

// Frosts what is already painted behind the node's box (CSS
// backdrop-filter): a plate of that backdrop, blurred by `blur` and
// rounded by `radius`, drawn before the node's own paint, its shadow and
// its children. The frost is a pure blur: milk or tint is the node's own
// translucent fill, which lands on top. `blur` is in blur()'s number
// space and snaps the same way, so it does not animate. Pointer, focus
// and a11y ignore it.
//
// Paint snapshots the screen once for every plate in a frame, so plates
// form one run. In tree order every backdrop comes before any glass, and
// once a run starts, the first node that paints anything itself (a fill,
// text, a scope tag such as shadow() or transform(), a clip, a seat) ends
// it, a backdrop node's own paint included, after its plate. Wrappers
// that only lay out keep it going. A backdrop that breaks the run is left
// out, and paintTree returns why for the first one (FrostOrder); the host
// asserts on it.
//
// Frost sees only what Glim drew: native views (seat()) composite above
// Glim's surface, so it cannot see them.
struct BackdropTag {
  float blur = 0.f;
  int radius = 0;
};

inline BackdropTag backdrop(BackdropTag b) { return b; }

template <>
struct is_tag<BackdropTag> : std::true_type {};

template <>
struct is_slot_tag<BackdropTag> : std::true_type {};

// Why paintTree left out a backdrop plate (BackdropTag): it came after a
// glass, or after its frost run had ended.
enum class FrostOrder : std::uint8_t { Ok, AfterGlass, SecondRun };

inline const char* describe(FrostOrder o) {
  switch (o) {
    case FrostOrder::Ok:
      return "frost plates in order";
    case FrostOrder::AfterGlass:
      return "backdrop after a glass: every backdrop comes before any glass (BackdropTag)";
    case FrostOrder::SecondRun:
      return "backdrop after its frost run ended: backdrops form one run (BackdropTag)";
  }
  return "";
}

}  // namespace toolkit
}  // namespace glim
