#include "RenderBenchmark.h"

#include "Hell/Backend/BackEnd.h"
#include "Hell/Render/API/OpenGL/Types/GL_timer.h"
#include "Unloved/Camera/Camera.h"
#include "Unloved/Config/Config.h"
#include "Unloved/Config/FlashlightConfig.h"
#include "Unloved/Objects/Lighting/SpotLight.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Render/Renderer_settings.h"
#include "Unloved/Systems/DirtyTracker/DirtyTracker.h"
#include "Unloved/World/World.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <string>

namespace Unloved::RenderBenchmark {
    namespace {
        constexpr int WARMUP_FRAMES = 120;
        constexpr int SAMPLE_FRAMES = 120;
        constexpr int WINDOW_WIDTH = 1280;
        constexpr int WINDOW_HEIGHT = 720;
        constexpr glm::vec3 CAMERA_POSITION(46.0f, 34.0f, 61.0f);
        constexpr glm::vec3 CAMERA_ROTATION(-0.10f, 0.0f, 0.0f);

        struct Sample {
            double updateMs;
            double gpuMs;
            double pointShadowCpuMs;
            double pointShadowGpuMs;
            size_t sceneItems;
            size_t terrainDraws;
            size_t pointLights;
            size_t staticShadowDraws;
            size_t compositeShadowDraws;
            size_t activeSpotShadowLayers;
            size_t spotShadowGeometryDraws;
            size_t spotShadowTerrainDraws;
            double spotShadowGpuMs;
            double moonShadowGpuMs;
            double deferredLightingGpuMs;
            double hairLightingGpuMs;
            double fogGpuMs;
        };

        std::array<Sample, SAMPLE_FRAMES> g_samples;
        Camera g_camera;
        int g_frameCount = 0;
        bool g_active = false;
        bool g_staticShadowCache = false;
        bool g_flashlight = false;

        size_t CountShadowDraws(const PointLightShadowMapDrawCommands& batches) {
            using Lists = PointLightShadowMapDrawCommands;
            constexpr std::array groups{
                &Lists::assetGeometry, &Lists::assetGeometryAlphaDiscard, &Lists::assetGeometryHair,
                &Lists::assetGeometrySkinned, &Lists::assetGeometrySkinnedAlphaDiscard, &Lists::assetGeometrySkinnedHair,
                &Lists::assetGeometrySkinnedNonDeforming, &Lists::assetGeometrySkinnedNonDeformingAlphaDiscard,
                &Lists::assetGeometrySkinnedNonDeformingHair, &Lists::procedural,
            };

            size_t count = 0;
            for (const auto group : groups) {
                for (const auto& cube : batches.*group) {
                    for (const auto& face : cube) count += face.size();
                }
            }
            return count;
        }
    }

    bool Start(bool staticShadowCache, bool flashlight) {
        auto* window = static_cast<GLFWwindow*>(Hell::BackEnd::GetWindowPointer());
        if (!window || Hell::BackEnd::GetAPI() != API::OPENGL || !OPENGL_PROFILING) return false;

        g_active = true;
        g_staticShadowCache = staticShadowCache;
        g_flashlight = flashlight;
        glfwSetWindowAttrib(window, GLFW_RESIZABLE, GLFW_FALSE);
        glfwSetWindowSize(window, WINDOW_WIDTH, WINDOW_HEIGHT);
        glfwSwapInterval(0);
        g_camera.SetPosition(CAMERA_POSITION);
        g_camera.SetEulerRotation(CAMERA_ROTATION);
        return true;
    }

    bool IsActive() { return g_active; }
    bool IsSceneFrozen() { return g_active && g_frameCount > 0; }
    Camera* GetCamera() { return g_active ? &g_camera : nullptr; }

    void MarkDynamicShadowBounds() {
        Renderer::GetCurrentRendererSettings().enableStaticShadowMapCaching = g_staticShadowCache;
        if (g_flashlight && g_frameCount == 0) {
            SpotLight* light = World::GetSpotLightByObjectId(World::AddSpotLight(0, 0));
            if (light) {
                SpotLightData data;
                data.position = g_camera.GetPosition();
                data.direction = g_camera.GetForward();
                data.range = Config::Flashlight::GetSettings().range;
                data.projectionView = glm::perspective(glm::radians(data.shadowHalfAngleDegrees * 2.0f), 1.0f, 0.05f, data.range) *
                                      g_camera.GetViewMatrix();
                data.modifier = 1.0f;
                light->SetData(data);
            }
        }
        // Model a steady stream of dynamic shadow invalidations across the scene.
        // The normal dirty tracker and cache decide how to rebuild the composite maps.
        DirtyTracker::AddDirtyBounds({
            .boundsMin = glm::vec3(-256.0f),
            .boundsMax = glm::vec3(256.0f),
        });
    }

    bool CaptureFrame(double updateMilliseconds) {
        const int sampleIndex = g_frameCount++ - WARMUP_FRAMES;
        if (sampleIndex < 0) return false;

        const auto& draws = RenderDataManager::GetDrawInfoSet();
        Sample& sample = g_samples[sampleIndex];
        sample.updateMs = updateMilliseconds;
        sample.gpuMs = Renderer::GetTotalGPUTimeFloat();
        const auto& timer = GetTimer();
        timer.TryGetZoneTiming(POINT_SHADOW_ZONE, sample.pointShadowCpuMs, sample.pointShadowGpuMs);
        double unusedCpuMs = 0.0;
        timer.TryGetZoneTiming("RenderFlashLightShadowMaps", unusedCpuMs, sample.spotShadowGpuMs);
        timer.TryGetZoneTiming("RenderMoonLightCascadedShadowMaps", unusedCpuMs, sample.moonShadowGpuMs);
        timer.TryGetZoneTiming("LightingPassRE", unusedCpuMs, sample.deferredLightingGpuMs);
        timer.TryGetZoneTiming("HairForwardLightingPassRE", unusedCpuMs, sample.hairLightingGpuMs);
        timer.TryGetZoneTiming("RayMarchFog", unusedCpuMs, sample.fogGpuMs);
        const auto& spotShadows = RenderDataManager::GetFlashLightShadowMapDrawInfo();
        for (int layer = 0; layer < MAX_SHADOWED_SPOT_LIGHTS; ++layer) {
            if (!spotShadows.active[layer]) continue;
            ++sample.activeSpotShadowLayers;
            sample.spotShadowGeometryDraws += spotShadows.flashlightShadowMapGeometry[layer].size();
            sample.spotShadowTerrainDraws += spotShadows.heightMapMeshIds[layer].size();
        }
        sample.sceneItems = RenderDataManager::GetSceneRenderItems().size();
        sample.terrainDraws = draws.heightMap[0].size();
        sample.pointLights = RenderDataManager::GetGPULights().size();
        sample.staticShadowDraws = CountShadowDraws(draws.staticHiResShadowMapDrawCommands) +
                                   CountShadowDraws(draws.staticLowResShadowMapDrawCommands);
        sample.compositeShadowDraws = CountShadowDraws(draws.compositeHiResShadowMapDrawCommands) +
                                      CountShadowDraws(draws.compositeLowResShadowMapDrawCommands);
        return sampleIndex + 1 == SAMPLE_FRAMES;
    }

    bool WriteReport() {
        if (g_frameCount != WARMUP_FRAMES + SAMPLE_FRAMES) return false;
        if (g_flashlight && std::ranges::any_of(g_samples, [](const Sample& sample) {
            return sample.activeSpotShadowLayers == 0 ||
                   (sample.spotShadowGeometryDraws == 0 && sample.spotShadowTerrainDraws == 0);
        })) {
            std::cerr << "The flashlight benchmark did not submit spotlight shadow draws in every measured frame.\n";
            return false;
        }

        const std::string filename = std::string(g_flashlight ? "benchmark-flashlight-cache-" : "benchmark-cache-") +
                                     (g_staticShadowCache ? "on.csv" : "off.csv");
        const auto& resolution = Config::GetResolutions().gBuffer;
        std::ofstream report(filename);
        report.imbue(std::locale::classic());
        report << "sample,static_cache,gbuffer_width,gbuffer_height,drawable_width,drawable_height,update_ms,gpu_ms_avg60,"
                  "point_shadow_cpu_ms_avg60,point_shadow_gpu_ms_avg60,scene_items,terrain_draws,point_lights,"
                  "static_shadow_draws,composite_shadow_draws,active_spot_shadow_layers,spot_shadow_gpu_ms_avg60,"
                  "moon_shadow_gpu_ms_avg60,deferred_lighting_gpu_ms_avg60,hair_lighting_gpu_ms_avg60,fog_gpu_ms_avg60,"
                  "spot_shadow_geometry_draws,spot_shadow_terrain_draws\n";
        report << std::fixed << std::setprecision(4);
        for (size_t i = 0; i < g_samples.size(); ++i) {
            const Sample& sample = g_samples[i];
            report << i + 1 << ',' << g_staticShadowCache << ',' << resolution.x << ',' << resolution.y << ','
                   << Hell::BackEnd::GetDrawableWidth() << ',' << Hell::BackEnd::GetDrawableHeight() << ','
                   << sample.updateMs << ',' << sample.gpuMs << ',' << sample.pointShadowCpuMs << ',' << sample.pointShadowGpuMs << ','
                   << sample.sceneItems << ',' << sample.terrainDraws << ',' << sample.pointLights << ','
                   << sample.staticShadowDraws << ',' << sample.compositeShadowDraws << ',' << sample.activeSpotShadowLayers << ','
                   << sample.spotShadowGpuMs << ',' << sample.moonShadowGpuMs << ',' << sample.deferredLightingGpuMs << ','
                   << sample.hairLightingGpuMs << ',' << sample.fogGpuMs << ',' << sample.spotShadowGeometryDraws << ','
                   << sample.spotShadowTerrainDraws << '\n';
        }
        report.close();
        if (!report) return false;
        std::cout << "Wrote " << SAMPLE_FRAMES << " samples to " << filename << '\n';
        return true;
    }
}
