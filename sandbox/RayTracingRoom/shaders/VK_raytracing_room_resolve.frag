#version 460

layout(location = 0) in vec2 v_uv;
layout(set = 0, binding = 0) uniform sampler2D accumulation;
layout(location = 0) out vec4 color;

void main() {
    vec3 linear = texture(accumulation, v_uv).rgb * 0.95;
    vec3 mapped = clamp((linear * (2.51 * linear + 0.03)) /
        (linear * (2.43 * linear + 0.59) + 0.14), 0.0, 1.0);
    color = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}
