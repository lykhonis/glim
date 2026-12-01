#pragma once

#include <string_view>
#include <vector>

#include "Factories.h"

namespace glimlint {

// Rule ids, as written in tools/glim-lint/allowlist.txt.
inline constexpr std::string_view kRuleToolkitNamespace = "toolkit-namespace";
inline constexpr std::string_view kRuleToolkitDetail = "toolkit-detail";
inline constexpr std::string_view kRulePlatformMacro = "platform-macro";
inline constexpr std::string_view kRuleSinkPush = "sink-push";
inline constexpr std::string_view kRulePaintBody = "paint-body";

// Example rules over one file's source:
//  toolkit-namespace: no `namespace glim::toolkit` (or `toolkit` inside
//    `glim`) reopened; apps live in their own namespace.
//  toolkit-detail: no `toolkit::detail::`, and no unqualified `detail::`
//    inside a reopened toolkit namespace.
//  sink-push: no direct `pushGlass`/`pushShadow` sink calls; tags own them.
//  paint-body: no `snprintf`, `to_string` or `.store` inside a `paint(`
//    body; values arrive formatted as props.
std::vector<Finding> checkExampleLayering(std::string_view file, std::string_view src);

// Platform rule: no `#if`/`#ifdef`/`#ifndef`/`#elif` on a platform macro
// (__APPLE__, __ANDROID__, TARGET_OS_*, __EMSCRIPTEN__, __linux__, _WIN32).
std::vector<Finding> checkPlatformMacros(std::string_view file, std::string_view src);

// A platform seam file says its platform in its name: FooApple.mm,
// FooMetal.mm, FooAndroid.cpp, FooVulkan.cpp, FooNone.cpp.
bool isPlatformSeam(std::string_view file);

}  // namespace glimlint
