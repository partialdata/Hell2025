const int SHADOW_CASCADE_COUNT = 5;
// Match the overlap used to fit the cascades in RendererUtil.cpp.
const float MOON_CASCADE_BLEND_FRACTION = 0.10;
const vec2 MOON_SHADOW_TAPS[3] = vec2[](vec2(1.0, 1.0), vec2(1.0, -1.0), vec2(-1.0, -1.0));

float SampleMoonShadowCascade(vec3 worldPosition, float bias, int layer, uint viewportIndex) {
    mat4 lightProjectionView = viewportDataArr[viewportIndex].csmLightProjectionView[layer];
    vec4 lightClipPosition = lightProjectionView * vec4(worldPosition, 1.0);
    vec3 ndc = lightClipPosition.xyz / lightClipPosition.w;
    vec2 uv = ndc.xy * vec2(0.5, -0.5) + 0.5;

    float cascadeFar = layer == SHADOW_CASCADE_COUNT - 1 ? u_cascadeFarPlane : u_cascadePlaneDistances[layer];
    float referenceDepth = ndc.z - bias / (cascadeFar * 10.5);
    vec2 tapSpacing = 2.0 / vec2(textureSize(u_shadowMapCascadeArray, 0).xy);
    uint arrayLayer = uint(layer) + viewportIndex * SHADOW_CASCADE_COUNT;

    float shadow = 0.0;
    for (int i = 0; i < MOON_SHADOW_TAPS.length(); ++i) {
        vec2 sampleUV = clamp(uv + MOON_SHADOW_TAPS[i] * tapSpacing, 0.0, 1.0);
        float closestDepth = textureLod(u_shadowMapCascadeArray, vec3(sampleUV, float(arrayLayer)), 0.0).r;
        shadow += referenceDepth > closestDepth ? 1.0 : 0.0;
    }
    return 1.0 - shadow / float(MOON_SHADOW_TAPS.length());
}

vec3 ShadowCalculationCSM(vec3 fragPosWorldSpace, vec3 normal, vec3 lightDir, mat4 viewMatrix, uint viewportIndex) {
    float viewDepth = abs((viewMatrix * vec4(fragPosWorldSpace, 1.0)).z);
    vec3 receiverPosition = fragPosWorldSpace + normal * 0.05;
    float bias = max(0.05 * (1.0 - dot(normal, lightDir)), 0.005);

    for (int layer = 0; layer < SHADOW_CASCADE_COUNT - 1; ++layer) {
        float split = u_cascadePlaneDistances[layer];
        if (viewDepth >= split) continue;

        float visibility = SampleMoonShadowCascade(receiverPosition, bias, layer, viewportIndex);
        float blendStart = split * (1.0 - MOON_CASCADE_BLEND_FRACTION);
        if (viewDepth > blendStart) {
            float nextVisibility = SampleMoonShadowCascade(receiverPosition, bias, layer + 1, viewportIndex);
            visibility = mix(visibility, nextVisibility, smoothstep(blendStart, split, viewDepth));
        }
        return vec3(visibility);
    }

    return vec3(SampleMoonShadowCascade(receiverPosition, bias, SHADOW_CASCADE_COUNT - 1, viewportIndex));
}
