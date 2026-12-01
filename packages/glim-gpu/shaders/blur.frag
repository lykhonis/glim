#version 450

struct Instance {
    vec4 rect;
    vec4 uv;
    vec4 extra;
    vec4 pill0;
    vec4 pill1;
    vec4 pill2;
    vec4 pill3;
    vec4 radii;
};

layout(std430, set = 0, binding = 0) readonly buffer Instances {
    Instance instances[];
};

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local;
layout(location = 2) flat in int v_iid;
layout(location = 0) out vec4 out_color;

#define inst instances[v_iid]

layout(set = 0, binding = 2) uniform texture2D tex;
layout(set = 0, binding = 6) uniform sampler samp;

float sdRoundBox(vec2 p, vec2 b, float r) {
    r = min(r, min(b.x, b.y));
    const vec2 q = abs(p) - b + vec2(r);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}

vec4 pillAt(int i) {
    if (i == 1) {
        return inst.pill1;
    }
    if (i == 2) {
        return inst.pill2;
    }
    if (i == 3) {
        return inst.pill3;
    }
    return inst.pill0;
}

float radiusAt(int i) {
    if (i == 1) {
        return inst.radii.y;
    }
    if (i == 2) {
        return inst.radii.z;
    }
    if (i == 3) {
        return inst.radii.w;
    }
    return inst.radii.x;
}

float fieldSdf(vec2 p) {
    const int count = max(1, int(inst.extra.w) & 7);
    float sdf = 1e6;
    for (int i = 0; i < 4; ++i) {
        if (i >= count) {
            break;
        }
        const vec4 pill = pillAt(i);
        const vec2 c = pill.xy + 0.5 * pill.zw;
        const float d = sdRoundBox(p - c, 0.5 * pill.zw, radiusAt(i));
        sdf = (i == 0) ? d : min(sdf, d);
    }
    return sdf;
}

void main() {
    const bool flatten = ((int(inst.extra.w) >> 3) & 1) != 0;
    const vec2 size = inst.rect.zw;
    const vec2 p = v_local * size;
    const float sdf = fieldSdf(p);
    const float aa = max(fwidth(sdf), 1e-3);
    const float mask = clamp(-sdf / aa, 0.0, 1.0);
    if (mask < 0.001) {
        out_color = vec4(0.0);
        return;
    }
    // The backdrop arrives blurred (blurGlass); the plate masks it.
    vec3 col = textureLod(sampler2D(tex, samp), clamp(v_uv, 0.0, 1.0), 0.0).rgb;
    if (flatten) {
        const float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
        col = mix(vec3(0.18), vec3(0.92), step(0.45, lum));
    }
    out_color = vec4(col * mask, mask);
}
