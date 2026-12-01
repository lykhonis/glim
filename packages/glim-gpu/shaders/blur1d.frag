#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_extra;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 2) uniform texture2D tex;
layout(set = 0, binding = 6) uniform sampler samp;

// One Gaussian pass of sigma (extra.x) output texels, one uv step
// (extra.yz) per texel. Taps go no further along the pass than extra.w,
// so a pass over the top-left of a larger texture stays inside it.
void main() {
    const float sigma = max(v_extra.x, 0.001);
    // Capped kernel: the renderer splits wide sigmas into narrower passes.
    const int radius = clamp(int(ceil(3.0 * sigma)), 1, 12);
    const vec2 last = v_extra.y != 0.0 ? vec2(v_extra.w, 1e6) : vec2(1e6, v_extra.w);
    vec4 acc = vec4(0.0);
    float wt = 0.0;
    for (int k = -12; k <= 12; ++k) {
        if (abs(k) > radius) {
            continue;
        }
        const float d = float(k) / sigma;
        const float w = exp(-0.5 * d * d);
        acc += textureLod(sampler2D(tex, samp), min(v_uv + v_extra.yz * float(k), last), 0.0) * w;
        wt += w;
    }
    out_color = acc / max(wt, 1e-5);
}
