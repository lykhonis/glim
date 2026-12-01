#version 450

// A span (shape.y = 0) draws its rect as is. A shape (shape.y = 1) is a
// rounded rect filled or stroked (shape.x = stroke width), padded for its
// antialiased edge like the rounded instance.
struct Instance {
    vec4 rect;
    vec4 grad;
    vec4 misc;
    vec4 colors[8];
    vec4 off0;
    vec4 off1;
    vec4 radii;
    vec4 shape;
};

layout(std430, set = 0, binding = 0) readonly buffer Instances {
    Instance instances[];
};

layout(std430, set = 0, binding = 1) readonly buffer Uniforms {
    mat4 projection;
};

layout(location = 0) out vec2 v_pos;
layout(location = 1) flat out uint v_iid;

void main() {
    const vec2 unit[6] = vec2[](
        vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
        vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0, 1.0));
    const vec2 p = unit[gl_VertexIndex];
    const Instance inst = instances[gl_InstanceIndex];
    const float pad = inst.shape.y > 0.5 ? inst.shape.x * 0.5 + 1.0 : 0.0;
    const vec2 pos = inst.rect.xy - pad + p * (inst.rect.zw + 2.0 * pad);
    gl_Position = projection * vec4(pos, 0.0, 1.0);
    v_pos = pos;
    v_iid = uint(gl_InstanceIndex);
}
