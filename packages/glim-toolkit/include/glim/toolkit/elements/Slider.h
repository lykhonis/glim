#pragma once

#include <optional>
#include <utility>

#include "glim/toolkit/ConfigureFwd.h"
#include "glim/toolkit/Custom.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/State.h"
#include "glim/toolkit/elements/Adjustable.h"
#include "glim/toolkit/elements/Drag.h"

namespace glim {
namespace toolkit {

// A value in lo..hi on a horizontal track: press or drag to set it, Left and
// Right or a screen reader's adjust to step it. Values land on whole steps.
struct Slider {
  static constexpr const char* kKind = "Slider";
  static constexpr float kHeight = 24.0f;
  static constexpr float kKnob = 18.0f;
  State<float> value;
  float lo = 0.0f;
  float hi = 1.0f;
  float step = 0.0f;
  float width = 200.0f;
  // The track position x maps to, snapped and clamped.
  float at(const Box& box, float x) const;
};

// The slider's track and knob at its value. Paint only: the adjustable
// around it is the control.
struct SliderTrack {
  static constexpr const char* kKind = "SliderTrack";
  const char* kind() const { return kKind; }
  Slider slider;
  Box place(Constraints c, const Engine&) const {
    return resolveSize(slider.width, Slider::kHeight, c);
  }
  void paint(const Box& box, AnySink& sink, const Engine& e) const;
};

template <class... As>
auto slider(Slider s, As&&... as) {
  Adjustable a{
    .value = s.value,
    .lo = s.lo,
    .hi = s.hi,
    .step = s.step,
    .grid = s.step,
    // A press jumps to its point and a drag follows; the release keeps it.
    .drag = [s](const Drag& d, float) -> std::optional<float> {
      if (d.phase == Drag::Phase::Up) return std::nullopt;
      return s.at(d.box, d.at.x);
    },
    .kindName = Slider::kKind,
  };
  a.children.push_back(Block{Custom{SliderTrack{s}}});
  configureTags(a, std::forward<As>(as)...);
  return finish(std::move(a), std::forward<As>(as)...);
}

}  // namespace toolkit
}  // namespace glim
