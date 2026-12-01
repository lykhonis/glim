#include "glim/toolkit/elements/Slider.h"

#include <algorithm>

#include "glim/toolkit/Custom.h"
#include "glim/toolkit/Theme.h"
#include "glim/toolkit/elements/Adjustable.h"

namespace glim {
namespace toolkit {

float Slider::at(const Box& box, float x) const {
  const float track = std::max(1.0f, box.w - kKnob);
  const float t = std::clamp((x - box.x - kKnob / 2) / track, 0.0f, 1.0f);
  return detail::snapValue(lo + t * (hi - lo), lo, hi, step);
}

void SliderTrack::paint(const Box& box, AnySink& sink, const Engine& e) const {
  const float lo = slider.lo;
  const float hi = slider.hi;
  const float kKnob = Slider::kKnob;
  const std::uint32_t ink = themeColor(e, kThemeInkOnLight);
  const float t = hi == lo ? 0.0f : (*slider.value - lo) / (hi - lo);
  const float cy = box.y + box.h / 2;
  const float x0 = box.x + kKnob / 2;
  const float knobX = x0 + t * (box.w - kKnob);
  sink.fillRounded({x0, cy - 2, box.w - kKnob, 4}, 2, (ink & 0xffffff00u) | 0x40u);
  sink.fillRounded({x0, cy - 2, knobX - x0, 4}, 2, (ink & 0xffffff00u) | 0xc0u);
  sink.fillRounded(
    {knobX - kKnob / 2, cy - kKnob / 2, kKnob, kKnob}, static_cast<int>(kKnob / 2), ink
  );
}

}  // namespace toolkit
}  // namespace glim
