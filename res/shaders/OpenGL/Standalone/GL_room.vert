#version 450 core

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_uv;

uniform mat4 u_projectionView;
uniform mat4 u_model;

out vec3 v_worldPosition;
out vec3 v_worldNormal;
out vec2 v_uv;

void main() {
    vec4 worldPosition = u_model * vec4(a_position, 1.0);
    v_worldPosition = worldPosition.xyz;
    v_worldNormal = transpose(inverse(mat3(u_model))) * a_normal;
    v_uv = a_uv;
    gl_Position = u_projectionView * worldPosition;
}
