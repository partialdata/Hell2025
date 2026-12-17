#version 460
#extension GL_EXT_ray_query : require

layout(set = 0, binding = 0) uniform accelerationStructureEXT room;
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 color;

layout(push_constant) uniform RoomSettings {
    vec4 eyeAndAspect;
    vec4 forwardAndSamples;
    vec4 lightCenterAndHistoryCount;
    vec4 lightHalfSizeAndDirectOnly;
} settings;

const float PI = 3.141592653589793;
const float RAY_BIAS = 0.0025;
const float MAX_DISTANCE = 60.0;
const vec3 LIGHT_EMISSION = vec3(12.0, 9.4, 6.9);

const uint WALL = 0u;
const uint FLOOR = 1u;
const uint TEAL = 2u;
const uint RED = 3u;
const uint PLINTH = 4u;
const uint LIGHT = 5u;
const uint CHROME = 6u;
const uint COPPER = 7u;
const uint CERAMIC = 8u;

struct Surface {
    vec3 albedo;
    float roughness;
    bool metallic;
};

struct Hit {
    vec3 position;
    vec3 normal;
    uint material;
};

float Random(inout uint state) {
    state = state * 747796405u + 2891336453u;
    uint hash = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return float((hash >> 22u) ^ hash) * (1.0 / 4294967296.0);
}

vec3 BoxNormal(vec3 point) {
    vec3 a = abs(point);
    if (a.x >= a.y && a.x >= a.z) return vec3(sign(point.x), 0.0, 0.0);
    if (a.y >= a.z) return vec3(0.0, sign(point.y), 0.0);
    return vec3(0.0, 0.0, sign(point.z));
}

bool Trace(vec3 origin, vec3 direction, out Hit hit) {
    rayQueryEXT query;
    rayQueryInitializeEXT(query, room, gl_RayFlagsOpaqueEXT, 0xff, origin, RAY_BIAS, direction, MAX_DISTANCE);
    while (rayQueryProceedEXT(query)) {}
    if (rayQueryGetIntersectionTypeEXT(query, true) != gl_RayQueryCommittedIntersectionTriangleEXT) return false;

    float distance = rayQueryGetIntersectionTEXT(query, true);
    hit.position = origin + direction * distance;
    hit.material = rayQueryGetIntersectionInstanceCustomIndexEXT(query, true);
    vec3 objectPoint = rayQueryGetIntersectionObjectRayOriginEXT(query, true) +
        rayQueryGetIntersectionObjectRayDirectionEXT(query, true) * distance;
    vec3 objectNormal = hit.material >= CHROME ? normalize(objectPoint) : BoxNormal(objectPoint);
    mat3 normalTransform = transpose(mat3(rayQueryGetIntersectionWorldToObjectEXT(query, true)));
    hit.normal = normalize(normalTransform * objectNormal);
    if (dot(hit.normal, direction) > 0.0) hit.normal = -hit.normal;
    return true;
}

bool Occluded(vec3 origin, vec3 direction, float distance) {
    rayQueryEXT query;
    rayQueryInitializeEXT(query, room, gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT,
        0xff, origin, RAY_BIAS, direction, distance - RAY_BIAS);
    while (rayQueryProceedEXT(query)) {}
    return rayQueryGetIntersectionTypeEXT(query, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}

Surface GetSurface(Hit hit) {
    if (hit.material == CHROME) return Surface(vec3(0.93, 0.96, 0.99), 0.017, true);
    if (hit.material == COPPER) return Surface(vec3(0.92, 0.48, 0.24), 0.22, true);
    if (hit.material == CERAMIC) return Surface(vec3(0.025, 0.27, 0.48), 0.16, false);
    if (hit.material == TEAL) return Surface(vec3(0.038, 0.27, 0.24), 0.68, false);
    if (hit.material == RED) return Surface(vec3(0.48, 0.064, 0.026), 0.72, false);
    if (hit.material == PLINTH) return Surface(vec3(0.09, 0.11, 0.12), 0.3, false);
    if (hit.material == FLOOR) {
        vec2 tile = hit.position.xz * vec2(1.12, 1.12);
        vec2 edge = min(fract(tile), 1.0 - fract(tile));
        float grout = 1.0 - smoothstep(0.010, 0.028, min(edge.x, edge.y));
        vec2 index = floor(tile);
        float tone = fract(sin(dot(index, vec2(12.9898, 78.233))) * 43758.5453);
        return Surface(mix(vec3(0.21, 0.23, 0.23) * (0.82 + tone * 0.30), vec3(0.055), grout),
            mix(0.22, 0.68, grout), false);
    }
    return Surface(vec3(0.49, 0.43, 0.35), 0.76, false);
}

vec3 InBasis(vec3 axis, vec3 sampleDirection) {
    vec3 auxiliary = abs(axis.y) < 0.95 ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 tangent = normalize(cross(auxiliary, axis));
    return normalize(tangent * sampleDirection.x + cross(axis, tangent) * sampleDirection.y +
        axis * sampleDirection.z);
}

vec3 CosineDirection(vec3 normal, inout uint seed) {
    float radius = sqrt(Random(seed));
    float phi = 2.0 * PI * Random(seed);
    return InBasis(normal, vec3(radius * cos(phi), radius * sin(phi), sqrt(1.0 - radius * radius)));
}

vec3 GlossyDirection(vec3 incident, vec3 normal, float roughness, inout uint seed) {
    vec3 mirror = reflect(incident, normal);
    float alpha = roughness * roughness;
    float xi = min(Random(seed), 0.9995);
    float theta = atan(alpha * sqrt(xi / (1.0 - xi)));
    float phi = 2.0 * PI * Random(seed);
    vec3 halfVector = InBasis(normal, vec3(sin(theta) * cos(phi), sin(theta) * sin(phi), cos(theta)));
    vec3 reflected = reflect(incident, halfVector);
    return dot(reflected, normal) > 0.001 ? reflected : mirror;
}

vec3 DirectLight(Hit hit, Surface surface, vec3 eyeDirection, inout uint seed) {
    vec2 halfSize = settings.lightHalfSizeAndDirectOnly.xy;
    vec2 samplePosition = vec2(Random(seed), Random(seed)) * 2.0 - 1.0;
    vec3 lightPoint = settings.lightCenterAndHistoryCount.xyz + vec3(samplePosition.x * halfSize.x, -0.006,
        samplePosition.y * halfSize.y);
    vec3 toLight = lightPoint - hit.position;
    float distanceSquared = dot(toLight, toLight);
    float distance = sqrt(distanceSquared);
    vec3 direction = toLight / distance;
    float facing = max(dot(hit.normal, direction), 0.0);
    float lightFacing = max(direction.y, 0.0);
    if (facing <= 0.0 || lightFacing <= 0.0 ||
        Occluded(hit.position + hit.normal * RAY_BIAS, direction, distance)) return vec3(0.0);

    vec3 diffuse = surface.metallic ? vec3(0.0) : surface.albedo / PI;
    // In comparison mode, retain a direct highlight to make the material response visible.
    vec3 specular = vec3(0.0);
    if (settings.lightHalfSizeAndDirectOnly.z > 0.5) {
        vec3 halfVector = normalize(direction + eyeDirection);
        float exponent = clamp(2.0 / max(pow(surface.roughness, 4.0), 0.008) - 2.0, 2.0, 250.0);
        vec3 f0 = surface.metallic ? surface.albedo : vec3(0.04);
        specular = f0 * (exponent + 2.0) * pow(max(dot(hit.normal, halfVector), 0.0), exponent) / (2.0 * PI);
    }
    return LIGHT_EMISSION * (diffuse + specular) * (4.0 * halfSize.x * halfSize.y * facing * lightFacing / distanceSquared);
}

vec3 SampleRoom(vec3 origin, vec3 direction, inout uint seed) {
    vec3 radiance = vec3(0.0);
    vec3 throughput = vec3(1.0);
    bool specularBounce = true;
    bool directOnly = settings.lightHalfSizeAndDirectOnly.z > 0.5;
    for (int bounce = 0; bounce < 4; ++bounce) {
        Hit hit;
        if (!Trace(origin, direction, hit)) {
            // A little cool spill through the open wall behind the camera.
            radiance += throughput * vec3(0.035, 0.047, 0.066);
            break;
        }

        if (hit.material == LIGHT) {
            if (specularBounce && hit.normal.y < -0.9) radiance += throughput * LIGHT_EMISSION;
            break;
        }

        Surface surface = GetSurface(hit);
        radiance += throughput * DirectLight(hit, surface, -direction, seed);
        if (directOnly) break;

        float cosView = max(dot(-direction, hit.normal), 0.0);
        float fresnel = 0.04 + 0.96 * pow(1.0 - cosView, 5.0);
        specularBounce = surface.metallic || Random(seed) < fresnel;
        if (specularBounce) {
            direction = GlossyDirection(direction, hit.normal, surface.roughness, seed);
            if (surface.metallic) throughput *= surface.albedo;
        } else {
            direction = CosineDirection(hit.normal, seed);
            throughput *= surface.albedo;
        }
        origin = hit.position + hit.normal * RAY_BIAS;
    }
    return radiance;
}

void main() {
    vec2 pixelSize = vec2(dFdx(v_uv.x), dFdy(v_uv.y));
    vec3 forward = settings.forwardAndSamples.xyz;
    vec3 right = normalize(cross(forward, vec3(0, 1, 0)));
    vec3 up = normalize(cross(right, forward));
    uvec2 pixel = uvec2(gl_FragCoord.xy);
    uint historyCount = uint(settings.lightCenterAndHistoryCount.w);
    uint seed = pixel.x * 1973u + pixel.y * 9277u + historyCount * 2697193u + 277803737u;
    vec3 sum = vec3(0.0);
    int sampleCount = int(settings.forwardAndSamples.w);
    for (int sampleIndex = 0; sampleIndex < sampleCount; sampleIndex++) {
        vec2 jitter = vec2(Random(seed), Random(seed)) - 0.5;
        vec2 uv = 2.0 * (v_uv + jitter * pixelSize) - 1.0;
        vec3 direction = normalize(forward + 0.49 * (uv.x * settings.eyeAndAspect.w * right - uv.y * up));
        sum += SampleRoom(settings.eyeAndAspect.xyz, direction, seed);
    }

    color = vec4(sum / float(sampleCount), 1.0 / float(historyCount + 1u));
}
