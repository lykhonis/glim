#pragma once

// The toolkit tags' golden scenes by name. The software test writes and
// checks the PNG; the GPU test checks its pixels against the same PNG.

#include <glim/paint/Context.h>

#include <optional>
#include <string_view>

#include "backdrop_tag_cases.h"
#include "blur_tag_cases.h"
#include "clip_cases.h"

namespace tag_scenes {

struct Scene {
  glim::Vec2 logical;
  void (*record)(glim::paint::Context&);
};

inline std::optional<Scene> named(std::string_view name) {
  if (name == "clip") return Scene{clip_cases::kLogical, clip_cases::record};
  if (name == "blur") return Scene{blur_tag_cases::kLogical, blur_tag_cases::record};
  if (name == "backdrop") return Scene{backdrop_tag_cases::kLogical, backdrop_tag_cases::record};
  return std::nullopt;
}

}  // namespace tag_scenes
