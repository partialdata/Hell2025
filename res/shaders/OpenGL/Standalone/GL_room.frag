#version 450 core

in vec3 v_worldPosition;
in vec3 v_worldNormal;
layout(location = 0) out vec4 outColor;

uniform vec3 u_baseColor;
uniform vec3 u_lightPosition;
uniform vec3 u_lightColor;
uniform float u_lightIntensity;

void main() {
    vec3 toLight = u_lightPosition - v_worldPosition;
    float distanceSquared = max(dot(toLight, toLight), 0.01);
    vec3 lightDirection = toLight * inversesqrt(distanceSquared);
    float diffuse = max(dot(normalize(v_worldNormal), lightDirection), 0.0);
    vec3 illumination = vec3(0.09) + u_lightColor * (diffuse * u_lightIntensity / distanceSquared);
    vec3 linearColor = u_baseColor * illumination;
    vec3 mappedColor = linearColor / (1.0 + linearColor);
    outColor = vec4(pow(mappedColor, vec3(1.0 / 2.2)), 1.0);
}
