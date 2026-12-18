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
        constexpr size_t MAX_DROPLETS = 96;
        constexpr size_t MAX_SPLATS = 128;
        constexpr float SPLAT_LIFETIME = 9.0f;
        constexpr glm::vec3 GLOW(0.20f, 2.6f, 0.055f);
        constexpr glm::vec3 UP(0.0f, 1.0f, 0.0f);

        struct Droplet {
            glm::vec3 position;
            glm::vec3 velocity;
            float radius;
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
            const float radius = drop.radius * Hell::Random::Float(1.7f, 3.0f);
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
            const glm::mat4 shape = glm::scale(glm::mat4(1.0f), glm::vec3(drop.radius));
            const float glow = 0.12f + 0.88f * std::max(0.0f, 1.0f - drop.age / 0.5f);
            Submit(meshItem, glm::translate(glm::mat4(1.0f), drop.position) * shape,
                glm::translate(glm::mat4(1.0f), previous) * shape, glow);
            return true;
        }
    }

    void SpawnHit(const glm::vec3& position, const glm::vec3& normal) {
        for (int i = 0; i < 10 && g_droplets.size() < MAX_DROPLETS; ++i) {
            const glm::vec3 spread(Hell::Random::Float(-1.3f, 1.3f), Hell::Random::Float(0.6f, 1.8f),
                Hell::Random::Float(-1.3f, 1.3f));
            g_droplets.push_back({ position + normal * 0.018f, normal * 1.3f + spread,
                Hell::Random::Float(0.013f, 0.025f) });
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
            Submit(meshItem, pose, pose, 0.10f * std::max(0.0f, 1.0f - splat.age / 1.7f));
        }
    }

    void Clear() {
        g_droplets.clear();
        g_splats.clear();
    }
}
