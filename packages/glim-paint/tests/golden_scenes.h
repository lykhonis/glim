#pragma once

// Paint's golden scenes by name. The software test writes and checks the
// PNG; the GPU test checks its pixels against the same PNG.

#include <glim/paint/Context.h>

#include <optional>
#include <string_view>

#include "rotated_cases.h"

namespace golden_scenes {

struct Scene {
  glim::Vec2 logical;
  void (*record)(glim::paint::Context&);
};

inline std::optional<Scene> named(std::string_view name) {
  if (name == "rotated-shapes") {
    return Scene{rotated_cases::kLogical, [](glim::paint::Context& ctx) {
                   rotated_cases::record(ctx, rotated_cases::Scene::Shapes);
                 }};
  }
  if (name == "rotated-gradients") {
    return Scene{rotated_cases::kLogical, [](glim::paint::Context& ctx) {
                   rotated_cases::record(ctx, rotated_cases::Scene::Gradients);
                 }};
  }
  return std::nullopt;
}

}  // namespace golden_scenes
