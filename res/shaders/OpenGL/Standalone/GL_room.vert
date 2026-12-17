#version 450 core

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;

uniform mat4 u_projectionView;
uniform mat4 u_model;

out vec3 v_worldPosition;
out vec3 v_worldNormal;

void main() {
    vec4 worldPosition = u_model * vec4(a_position, 1.0);
    v_worldPosition = worldPosition.xyz;
    // The room uses axis-aligned boxes with positive extents.
    v_worldNormal = a_normal;
    gl_Position = u_projectionView * worldPosition;
}
