#include "RenderDataManager.h"

#include "Hell/ResourceManagement/ResourceManager.h"
#include "Unloved/EditorSession/Interaction/EditorVisibility.h"
#include "Unloved/Objects/Lighting/Light.h"
#include "Unloved/Systems/ShadowMaps/ShadowMapManager.h"

#include <algorithm>
#include <cmath>

namespace Unloved::RenderDataManager {

    namespace {
        struct SubmittedPointShadow {
            uint64_t lightId;
            PointLightShadowData data;
        };

        std::vector<GPULight> g_gpuLights;
        std::vector<uint64_t> g_submittedLightIds;
        std::vector<uint64_t> g_previousLightIds;
        uint64_t g_pointLightListRevision = 0;
        // Only lights with an allocated cubemap need per-face data.
        std::vector<SubmittedPointShadow> g_pointShadows;
    }

    void BeginFramePointLights() {
        g_gpuLights.clear();
        g_submittedLightIds.clear();
        g_pointShadows.clear();
    }

    void UpdatePointLightListRevision() {
        if (g_submittedLightIds == g_previousLightIds) return;
        g_previousLightIds = g_submittedLightIds;
        ++g_pointLightListRevision;
    }

    void SubmitPointLight(const Light& light) {
        const uint64_t lightId = light.GetObjectId();
        const int32_t hiResShadowIndex = ShadowMapManager::GetHiResShadowMapIndex(lightId);
        const int32_t lowResShadowIndex = ShadowMapManager::GetLowResShadowMapIndex(lightId);
        if (hiResShadowIndex >= 0 || lowResShadowIndex >= 0) {
            auto& shadow = g_pointShadows.emplace_back();
            shadow.lightId = lightId;
            shadow.data.positionRadius = glm::vec4(light.GetPosition(), light.GetRadius());
            for (uint32_t face = 0; face < shadow.data.frustums.size(); ++face) {
                shadow.data.projectionViews[face] = light.GetProjectionView(face);
                shadow.data.frustums[face] = *light.GetFrustumByFaceIndex(face);
            }
        }

        if (EditorSession::Visibility::ShouldHide(lightId)) return;

        g_submittedLightIds.push_back(lightId);
        GPULight& gpuLight = g_gpuLights.emplace_back();
        gpuLight.colorR = light.GetColor().r;
        gpuLight.colorG = light.GetColor().g;
        gpuLight.colorB = light.GetColor().b;
        gpuLight.posX = light.GetPosition().x;
        gpuLight.posY = light.GetPosition().y;
        gpuLight.posZ = light.GetPosition().z;
        gpuLight.radius = light.GetRadius();
        gpuLight.strength = light.GetStrength();
        gpuLight.isDirtyForRaytracing = light.IsDirtyForRaytracing();
        gpuLight.hiResShadowMapIndex = hiResShadowIndex;
        gpuLight.lowResShadowMapIndex = lowResShadowIndex;
        gpuLight.worldBoundsMin = glm::vec4(light.GetWorldBoundsMin(), 0.0f);
        gpuLight.worldBoundsMax = glm::vec4(light.GetWorldBoundsMax(), 0.0f);

        IESProfile* iesProfile = nullptr;
        switch (light.GetIESProfileType()) {
            case IESProfileType::LAMP_0: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp0"); break;
            case IESProfileType::LAMP_1: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp1"); break;
            case IESProfileType::LAMP_2: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp2"); break;
            case IESProfileType::LAMP_3: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp3"); break;
            case IESProfileType::LAMP_4: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp4"); break;
            case IESProfileType::LAMP_5: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp5"); break;
            case IESProfileType::LAMP_6: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp6"); break;
            case IESProfileType::LAMP_7: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp7"); break;
            case IESProfileType::LAMP_8: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp8"); break;
            case IESProfileType::LAMP_9: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp9"); break;
            case IESProfileType::LAMP_10: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp10"); break;
            case IESProfileType::LAMP_11: iesProfile = Hell::ResourceManager::GetIESProfilePtr("Lamp11"); break;
            default: break;
        }

        if (iesProfile) {
            gpuLight.iesExposure = light.GetIESExposure();
            gpuLight.iesTextureIndex = iesProfile->GetTextureIndex();
            gpuLight.iesVScale = iesProfile->GetVScale();
            gpuLight.iesVBias = iesProfile->GetVBias();
            gpuLight.iesHScale = iesProfile->GetHScale();
            gpuLight.iesHBias = iesProfile->GetHBias();
            gpuLight.iesMaxIntensity = iesProfile->GetMaxIntensity();

            glm::vec3 forward = light.GetForward();
            if (glm::dot(forward, forward) < 0.0001f) {
                forward = glm::vec3(0.0f, -1.0f, 0.0f); // Default to straight down
            }
            else {
                forward = glm::normalize(forward);
            }

            float twist = glm::radians(light.GetTwist());
            glm::vec3 tempUp = (std::abs(forward.y) > 0.999f) ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
            glm::vec3 right = glm::normalize(glm::cross(tempUp, forward));
            glm::vec3 up = glm::cross(forward, right);
            glm::vec3 finalRight = right * std::cos(twist) + up * std::sin(twist);
            glm::vec3 finalUp = glm::cross(forward, finalRight);

            gpuLight.forward = forward;
            gpuLight.right = finalRight;
            gpuLight.up = finalUp;
        }
    }

    const std::vector<GPULight>& GetGPULights() {
        return g_gpuLights;
    }

    uint64_t GetPointLightListRevision() {
        return g_pointLightListRevision;
    }

    const PointLightShadowData* GetPointLightShadowData(uint64_t lightId) {
        const auto shadow = std::ranges::find(g_pointShadows, lightId, &SubmittedPointShadow::lightId);
        return shadow != g_pointShadows.end() ? &shadow->data : nullptr;
    }
}
