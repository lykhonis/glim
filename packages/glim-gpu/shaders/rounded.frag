#version 450
#extension GL_GOOGLE_include_directive : require

#include "rounded_coverage.glsl"

layout(location = 0) in vec2 v_logical;
layout(location = 1) flat in vec4 v_color;
layout(location = 2) flat in vec4 v_rect;
layout(location = 3) flat in vec4 v_radii;
layout(location = 4) flat in float v_strokeWidth;
layout(location = 0) out vec4 out_color;

void main() {
    out_color = v_color * roundedShapeCoverage(v_logical, v_rect, v_radii, v_strokeWidth);
}
