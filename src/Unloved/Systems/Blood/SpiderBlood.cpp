#include "SpiderBlood.h"

#include "Hell/Common/Random.h"
#include "Hell/Physics/Physics.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Render/RendererUtil.h"
#include "Unloved/Systems/HeightMap/HeightMap.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Unloved::SpiderBlood {
    namespace {
        constexpr size_t MAX_DROPLETS = 192;
        constexpr size_t MAX_SPLATS = 240;
        constexpr float SPLAT_LIFETIME = 13.0f;
        constexpr glm::vec3 GLOW(0.14f, 2.8f, 0.05f);
        constexpr glm::vec3 UP(0.0f, 1.0f, 0.0f);

        struct Droplet {
            glm::vec3 position;
            glm::vec3 velocity;
            float radius;
            float glowStrength;
            float age = 0.0f;
        };

        struct Splat {
            glm::mat4 transform;
            float age = 0.0f;
        };

        std::vector<Droplet> g_droplets;
        std::vector<Splat> g_splats;

        PhysXRayResult FindSurface(const glm::vec3& start, const glm::vec3& step, float distance) {
            auto hit = Hell::Physics::CastPhysXRayStaticEnvironment(start, step / distance, distance);
            if (hit.hitFound || step.y >= 0.0f) return hit;

            // Terrain meshes can render beyond the active PhysX heightfield tiles.
            glm::vec3 above = start;
            glm::vec3 below = start + step;
            const auto endHeight = HeightMap::SampleSurfaceHeight(below.x, below.z);
            if (!endHeight || below.y > *endHeight) return hit;

            for (int i = 0; i < 5; ++i) {
                const glm::vec3 middle = (above + below) * 0.5f;
                const auto height = HeightMap::SampleSurfaceHeight(middle.x, middle.z);
                if (height && middle.y <= *height) below = middle;
                else above = middle;
            }

            below.y = HeightMap::SampleSurfaceHeight(below.x, below.z).value_or(*endHeight);
            constexpr float spacing = 0.08f;
            const float x0 = HeightMap::SampleSurfaceHeight(below.x - spacing, below.z).value_or(below.y);
            const float x1 = HeightMap::SampleSurfaceHeight(below.x + spacing, below.z).value_or(below.y);
            const float z0 = HeightMap::SampleSurfaceHeight(below.x, below.z - spacing).value_or(below.y);
            const float z1 = HeightMap::SampleSurfaceHeight(below.x, below.z + spacing).value_or(below.y);
            hit.hitFound = true;
            hit.hitPosition = below;
            hit.hitNormal = glm::normalize(glm::vec3(x0 - x1, 2.0f * spacing, z0 - z1));
            return hit;
        }

        void AddSplat(const PhysXRayResult& contact, const Droplet& drop) {
            if (g_splats.size() == MAX_SPLATS) g_splats.erase(g_splats.begin());
            const glm::vec3 normal = contact.hitNormal;
            const glm::vec3 u = glm::normalize(glm::cross(glm::abs(normal.y) < 0.9f ? UP : glm::vec3(1, 0, 0), normal));
            const glm::vec3 v = glm::cross(normal, u);
            const float angle = Hell::Random::Float(0.0f, 6.2831853f);
            const glm::vec3 tangent = u * std::cos(angle) + v * std::sin(angle);
            const glm::vec3 bitangent = glm::cross(tangent, normal);
            const float radius = drop.radius * Hell::Random::Float(2.0f, 4.5f);
            g_splats.push_back({
                glm::mat4(glm::vec4(tangent * radius, 0.0f), glm::vec4(normal * 0.006f, 0.0f),
                    glm::vec4(bitangent * radius * 0.72f, 0.0f), glm::vec4(contact.hitPosition + normal * 0.004f, 1.0f))
            });
        }

        void Submit(const RenderItem& meshItem, const glm::mat4& transform, const glm::mat4& previous, float glow) {
            RenderItem item = meshItem;
            item.modelMatrix = transform;
            item.prevModelMatrix = previous;
            item.inverseModelMatrix = glm::inverse(transform);
            item.emissiveR = GLOW.r * glow;
            item.emissiveG = GLOW.g * glow;
            item.emissiveB = GLOW.b * glow;
            RendererUtil::UpdateRenderItemAABB(item);
            RenderDataManager::SubmitRenderItem(item);
        }

        bool UpdateDroplet(Droplet& drop, const RenderItem& meshItem, float deltaTime) {
            drop.age += deltaTime;
            if (drop.age >= 1.6f) return false;

            const glm::vec3 step = (drop.velocity - UP * (4.9f * deltaTime)) * deltaTime;
            const float distance = glm::length(step);
            if (distance > 0.0001f) {
                const auto contact = FindSurface(drop.position, step, distance);
                if (contact.hitFound) {
                    AddSplat(contact, drop);
                    return false;
                }
            }

            const glm::vec3 previous = drop.position;
            drop.position += step;
            drop.velocity -= UP * (9.8f * deltaTime);
            const glm::vec3 axis = distance > 0.0001f ? step / distance : UP;
            const glm::vec3 right = glm::normalize(glm::cross(glm::abs(axis.y) < 0.9f ? UP : glm::vec3(1, 0, 0), axis));
            const glm::vec3 forward = glm::cross(right, axis);
            const float stretch = std::clamp(glm::length(drop.velocity) * 0.8f, 1.1f, 3.6f);
            const glm::mat4 shape(glm::vec4(right * drop.radius, 0), glm::vec4(axis * (drop.radius * stretch), 0),
                glm::vec4(forward * drop.radius, 0), glm::vec4(0, 0, 0, 1));
            const float glow = drop.glowStrength * (0.15f + 0.85f * std::max(0.0f, 1.0f - drop.age / 0.65f));
            Submit(meshItem, glm::translate(glm::mat4(1.0f), drop.position) * shape,
                glm::translate(glm::mat4(1.0f), previous) * shape, glow);
            return true;
        }
    }

    void SpawnHit(const glm::vec3& position, const glm::vec3& normal, Burst burst) {
        size_t count = 24;
        float spreadSpeed = 1.75f;
        float size = 1.0f;
        float upwardSpeed = 2.1f;
        float outwardSpeed = 1.3f;
        if (burst == Burst::Sever) {
            count = 52;
            spreadSpeed = 3.0f;
            size = 1.12f;
        } else if (burst == Burst::Death) {
            count = 70;
            spreadSpeed = 3.25f;
            size = 1.22f;
        } else if (burst == Burst::Landing) {
            count = 28;
            spreadSpeed = 2.6f;
            size = 1.17f;
            upwardSpeed = 0.9f;
            outwardSpeed = 0.25f;
        } else if (burst == Burst::Rupture) {
            count = 96;
            spreadSpeed = 4.3f;
            size = 1.35f;
            upwardSpeed = 1.25f;
            outwardSpeed = 0.4f;
        }
        if (g_droplets.size() + count > MAX_DROPLETS) {
            const size_t remove = g_droplets.size() + count - MAX_DROPLETS;
            g_droplets.erase(g_droplets.begin(), g_droplets.begin() + remove);
        }
        for (size_t i = 0; i < count; ++i) {
            const glm::vec3 spread(Hell::Random::Float(-spreadSpeed, spreadSpeed), Hell::Random::Float(-0.4f, upwardSpeed),
                Hell::Random::Float(-spreadSpeed, spreadSpeed));
            const glm::vec3 scatter = spread - normal * glm::dot(spread, normal);
            g_droplets.push_back({ position + normal * 0.028f + scatter * 0.025f, normal * outwardSpeed + spread,
                Hell::Random::Float(0.007f, 0.026f) * size, Hell::Random::Float(0.55f, 1.22f) });
        }
        if (burst != Burst::Hit) {
            const auto ground = FindSurface(position, -UP * 2.0f, 2.0f);
            if (ground.hitFound) AddSplat(ground, { position, {},
                (burst == Burst::Rupture ? 0.17f : 0.075f) * size, 1.0f });
        }
        if (burst == Burst::Rupture) {
            for (const glm::vec3 offset : {glm::vec3(-0.32f, 0, 0.18f), glm::vec3(0.24f, 0, -0.24f), glm::vec3(0.36f, 0, 0.14f)}) {
                const auto ground = FindSurface(position + offset, -UP * 2.0f, 2.0f);
                if (ground.hitFound) AddSplat(ground, { position + offset, {}, 0.095f, 1.0f });
            }
        }
    }

    void Update(float deltaTime) {
        if (g_droplets.empty() && g_splats.empty()) return;
        const auto* model = Hell::ResourceManager::GetModelByName("Sphere");
        const int32_t materialIndex = Hell::ResourceManager::GetMaterialIndexByName("SpiderBlood");
        if (!model || model->GetMeshIndices().empty() || materialIndex < 0) return;

        RenderItem meshItem{};
        meshItem.meshId = model->GetMeshIndices().front();
        const auto* mesh = Hell::ResourceManager::GetMeshBuffer("AssetGeometry").GetMeshById(meshItem.meshId);
        if (!mesh) return;
        meshItem.materialIndex = materialIndex;
        meshItem.baseVertex = mesh->baseVertex;
        meshItem.baseIndex = mesh->baseIndex;
        meshItem.vertexCount = mesh->vertexCount;
        meshItem.indexCount = mesh->indexCount;
        meshItem.vulkanFlags = VULKAN_FLAG_EXCLUDE_FROM_TLAS;

        for (Splat& splat : g_splats) splat.age += deltaTime;
        std::erase_if(g_splats, [](const Splat& splat) { return splat.age >= SPLAT_LIFETIME; });

        for (size_t index = 0; index < g_droplets.size();) {
            if (UpdateDroplet(g_droplets[index], meshItem, deltaTime)) {
                ++index;
            } else {
                g_droplets[index] = g_droplets.back();
                g_droplets.pop_back();
            }
        }

        for (const Splat& splat : g_splats) {
            const float shrink = std::clamp((SPLAT_LIFETIME - splat.age) / 2.0f, 0.01f, 1.0f);
            const glm::mat4 pose = glm::scale(splat.transform, glm::vec3(shrink, 1.0f, shrink));
            Submit(meshItem, pose, pose, 0.15f * std::max(0.0f, 1.0f - splat.age / 3.0f));
        }
    }

    void Clear() {
        g_droplets.clear();
        g_splats.clear();
    }
}
