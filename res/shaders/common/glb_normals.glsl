#ifndef HELL_GLB_NORMALS_GLSL
#define HELL_GLB_NORMALS_GLSL

vec3 ApplyGlbNormal(vec3 normal, vec3 edge1, vec3 edge2, vec2 uvEdge1, vec2 uvEdge2, vec3 detail, float scale) {
    if (scale == 0.0) return normal;

    float determinant = uvEdge1.x * uvEdge2.y - uvEdge1.y * uvEdge2.x;
    if (abs(determinant) < 1e-10) return normal;

    // Recover the tangent handedness from UVs, including mirrored UV islands.
    vec3 tangent = (edge1 * uvEdge2.y - edge2 * uvEdge1.y) * sign(determinant);
    vec3 bitangent = (edge2 * uvEdge1.x - edge1 * uvEdge2.x) * sign(determinant);
    tangent = normalize(tangent - normal * dot(normal, tangent));
    vec3 crossed = cross(normal, tangent);
    bitangent = crossed * sign(dot(crossed, bitangent));
    detail.xy *= scale;
    return normalize(mat3(tangent, bitangent, normal) * detail);
}

#endif
