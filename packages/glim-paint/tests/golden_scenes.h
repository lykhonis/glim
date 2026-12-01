#pragma once

// Paint's golden scenes by name. The software test writes and checks the
// PNG; the GPU test checks its pixels against the same PNG.

#include <glim/paint/Context.h>

#include <optional>
#include <string_view>

#include "blur_cases.h"
#include "clip_cases.h"
#include "gradient_cases.h"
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
  if (name == "gradient-angles") {
    return Scene{gradient_cases::kLogical, [](glim::paint::Context& ctx) {
                   gradient_cases::record(ctx, gradient_cases::Scene::Angles);
                 }};
  }
  if (name == "gradient-isolated") {
    return Scene{gradient_cases::kLogical, [](glim::paint::Context& ctx) {
                   gradient_cases::record(ctx, gradient_cases::Scene::Isolated);
                 }};
  }
  if (name == "gradient-clipped") {
    return Scene{gradient_cases::kLogical, [](glim::paint::Context& ctx) {
                   gradient_cases::record(ctx, gradient_cases::Scene::Clipped);
                 }};
  }
  if (name == "clip-nested") {
    return Scene{clip_cases::kLogical, [](glim::paint::Context& ctx) {
                   clip_cases::record(ctx, clip_cases::Scene::Nested);
                 }};
  }
  if (name == "clip-empty") {
    return Scene{clip_cases::kLogical, [](glim::paint::Context& ctx) {
                   clip_cases::record(ctx, clip_cases::Scene::Empty);
                 }};
  }
  if (name == "clip-rounded") {
    return Scene{clip_cases::kLogical, [](glim::paint::Context& ctx) {
                   clip_cases::record(ctx, clip_cases::Scene::Rounded);
                 }};
  }
  if (name == "blur-frost") {
    return Scene{blur_cases::kLogical, [](glim::paint::Context& ctx) {
                   blur_cases::record(ctx, blur_cases::Scene::Frost);
                 }};
  }
  if (name == "blur-content") {
    return Scene{blur_cases::kLogical, [](glim::paint::Context& ctx) {
                   blur_cases::record(ctx, blur_cases::Scene::Content);
                 }};
  }
  return std::nullopt;
}

}  // namespace golden_scenes
