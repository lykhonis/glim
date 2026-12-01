#pragma once

// Text geometry: measure, break, truncate and align, in one place.
// Per-glyph raster stays paint-side.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "glim/toolkit/Custom.h"
#include "glim/toolkit/Layout.h"
#include "glim/toolkit/Measure.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/Tags.h"
#include "glim/toolkit/Tokens.h"

namespace glim {
namespace toolkit {
namespace text {

// What a run of text looks like for layout. Capabilities only.
struct Style {
  float size = Tokens::kTypeLine;  // px, the line box height
};

struct Request {
  std::string_view text;
  Style style;
  Box box{0, 0, kUnbounded, kUnbounded};  // origin, and the max width and height
  bool wrap = false;
  int align = kAlignLeft;
};

struct Line {
  Box box;  // the aligned line box; x is where its text paints
  std::string text;
};

struct Laid {
  std::vector<Line> lines;
  Box bounds;  // at the request's origin: the widest line, all lines tall
};

// Widths come from the engine's Measurer at style.size; without one,
// a fixed advance scaled by size / kTypeLine.
Laid layout(const Request& r, const Engine& e);

// Paints each line at its box origin, the top of its line box.
void draw(const Laid& laid, AnySink& sink, std::uint32_t ink, float size);

}  // namespace text
}  // namespace toolkit
}  // namespace glim
