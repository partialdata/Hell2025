#version 460 core

layout(binding = 0) uniform sampler2D u_texture;
layout(binding = 1) uniform sampler2D u_blueNoise;
uniform bool u_hasBlueNoise;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 outColor;

void main() {
    vec4 color = texture(u_texture, v_uv);

    if (u_hasBlueNoise) {
        ivec2 pixel = ivec2(gl_FragCoord.xy);
        float noise = texelFetch(u_blueNoise, pixel % textureSize(u_blueNoise, 0), 0).r;
        // Dither over one display code value to smooth dark gradients.
        color.rgb = clamp(color.rgb + (noise - 0.5) / 255.0, 0.0, 1.0);
    }

    outColor = color;
}
