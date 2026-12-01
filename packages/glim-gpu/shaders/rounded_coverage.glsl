// Coverage of a rounded rect, filled or stroked, at a logical position:
// the one shape function of every analytic rect instance. The CPU twin is
// roundedCoverage (packages/glim-paint/src/StripCoverage.cpp).

float roundedRectCoverage(vec2 p, vec4 rect, vec4 radii) {
    const vec2 center = rect.xy + 0.5 * rect.zw;
    const vec2 b = 0.5 * rect.zw;
    const vec2 q = p - center;
    float r = 0.0;
    if (q.x < 0.0 && q.y < 0.0) {
        r = radii.x;
    } else if (q.x >= 0.0 && q.y < 0.0) {
        r = radii.y;
    } else if (q.x < 0.0 && q.y >= 0.0) {
        r = radii.z;
    } else {
        r = radii.w;
    }
    const vec2 d = abs(q) - b + vec2(r);
    const float outside = length(max(d, vec2(0.0))) + min(max(d.x, d.y), 0.0) - r;
    // Full-pixel ramp: for straight edges this is the exact area
    // fraction, matching CPU tile overlap (see Strip.cpp). Do NOT
    // sharpen: a narrower ramp desyncs GPU from CPU on fractional
    // edges.
    return clamp(0.5 - outside, 0.0, 1.0);
}

// A stroke of strokeWidth > 0 is centred on the rect's edge: outer minus inner.
float roundedShapeCoverage(vec2 p, vec4 rect, vec4 radii, float strokeWidth) {
    if (strokeWidth <= 0.0) {
        return roundedRectCoverage(p, rect, radii);
    }
    const float halfw = strokeWidth * 0.5;
    const vec4 outer = vec4(rect.xy - halfw, rect.zw + strokeWidth);
    const float outerCov = roundedRectCoverage(p, outer, radii + halfw);
    const vec2 innerSize = rect.zw - strokeWidth;
    if (innerSize.x <= 0.0 || innerSize.y <= 0.0) {
        return outerCov;
    }
    const vec4 inner = vec4(rect.xy + halfw, innerSize);
    const vec4 irad = max(radii - halfw, vec4(0.0));
    return max(0.0, outerCov - roundedRectCoverage(p, inner, irad));
}
