#version 450 core

in vec3 v_worldPosition;
in vec3 v_worldNormal;
in vec2 v_uv;
layout(location = 0) out vec4 outColor;

uniform vec3 u_baseColor;
uniform vec3 u_lightPosition;
uniform vec3 u_lightColor;
uniform float u_lightIntensity;
uniform bool u_drawGlb;
uniform vec3 u_cameraPosition;
uniform vec4 u_materialFactors;
uniform int u_materialTextures;

layout(binding = 0) uniform sampler2D u_colorTexture;
layout(binding = 1) uniform sampler2D u_normalTexture;
layout(binding = 2) uniform sampler2D u_metallicRoughnessTexture;
layout(binding = 3) uniform sampler2D u_occlusionTexture;

vec3 GetSurfaceNormal() {
    vec3 normal = normalize(v_worldNormal);
    if ((u_materialTextures & 2) == 0) return normal;

    vec3 dpdx = dFdx(v_worldPosition);
    vec3 dpdy = dFdy(v_worldPosition);
    vec2 duvdx = dFdx(v_uv);
    vec2 duvdy = dFdy(v_uv);
    float determinant = duvdx.x * duvdy.y - duvdx.y * duvdy.x;
    if (abs(determinant) < 1e-10) return normal;

    // Reconstruct an oriented tangent frame from the mesh's UVs.
    vec3 tangent = (dpdx * duvdy.y - dpdy * duvdx.y) * sign(determinant);
    vec3 bitangent = (dpdy * duvdx.x - dpdx * duvdy.x) * sign(determinant);
    tangent = normalize(tangent - normal * dot(normal, tangent));
    vec3 crossed = cross(normal, tangent);
    bitangent = crossed * sign(dot(crossed, bitangent));
    vec3 detail = texture(u_normalTexture, v_uv).xyz * 2.0 - 1.0;
    detail.xy *= u_materialFactors.z;
    return normalize(mat3(tangent, bitangent, normal) * detail);
}

vec3 ShadeGlb(vec3 lightDirection, float distanceSquared) {
    const float pi = 3.14159265;
    vec3 base = u_baseColor;
    if ((u_materialTextures & 1) != 0) base *= texture(u_colorTexture, v_uv).rgb;
    // glTF uses G for roughness, B for metallic, and R for a bound occlusion map.
    vec2 roughnessMetallic = u_materialFactors.xy;
    if ((u_materialTextures & 4) != 0) roughnessMetallic *= texture(u_metallicRoughnessTexture, v_uv).gb;
    float occlusion = 1.0;
    if ((u_materialTextures & 8) != 0) {
        occlusion = mix(1.0, texture(u_occlusionTexture, v_uv).r, u_materialFactors.w);
    }

    float roughness = clamp(roughnessMetallic.x, 0.05, 1.0);
    float metallic = clamp(roughnessMetallic.y, 0.0, 1.0);
    vec3 normal = GetSurfaceNormal();
    vec3 view = normalize(u_cameraPosition - v_worldPosition);
    vec3 halfway = normalize(view + lightDirection);
    float nl = max(dot(normal, lightDirection), 0.0);
    float nv = max(dot(normal, view), 0.0);
    float nh = max(dot(normal, halfway), 0.0);
    float vh = max(dot(view, halfway), 0.0);

    float alpha = roughness * roughness;
    float alphaSquared = alpha * alpha;
    float distributionDenom = nh * nh * (alphaSquared - 1.0) + 1.0;
    float distribution = alphaSquared / (pi * distributionDenom * distributionDenom);
    float visibilityDenom = nl * sqrt(nv * nv * (1.0 - alphaSquared) + alphaSquared)
                          + nv * sqrt(nl * nl * (1.0 - alphaSquared) + alphaSquared);
    float visibility = 0.5 / max(visibilityDenom, 1e-5);
    vec3 reflectance = mix(vec3(0.04), base, metallic);
    vec3 fresnel = reflectance + (1.0 - reflectance) * pow(1.0 - vh, 5.0);
    vec3 diffuse = (1.0 - fresnel) * (1.0 - metallic) * base / pi;
    vec3 direct = (diffuse + distribution * visibility * fresnel) * nl * u_lightColor * u_lightIntensity / distanceSquared;
    return direct + 0.09 * base * occlusion * (1.0 - metallic);
}

void main() {
    vec3 toLight = u_lightPosition - v_worldPosition;
    float distanceSquared = max(dot(toLight, toLight), 0.01);
    vec3 lightDirection = toLight * inversesqrt(distanceSquared);
    float diffuse = max(dot(normalize(v_worldNormal), lightDirection), 0.0);
    vec3 illumination = vec3(0.09) + u_lightColor * (diffuse * u_lightIntensity / distanceSquared);
    vec3 linearColor = u_drawGlb ? ShadeGlb(lightDirection, distanceSquared) : u_baseColor * illumination;
    vec3 mappedColor = linearColor / (1.0 + linearColor);
    outColor = vec4(pow(mappedColor, vec3(1.0 / 2.2)), 1.0);
}
