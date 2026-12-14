#include "RenderBenchmark.h"

#include "Hell/Backend/BackEnd.h"
#include "Hell/Render/API/OpenGL/Types/GL_timer.h"
#include "Unloved/Camera/Camera.h"
#include "Unloved/Config/Config.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Render/Renderer_settings.h"
#include "Unloved/Systems/DirtyTracker/DirtyTracker.h"

#include <GLFW/glfw3.h>
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>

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
        };

        std::array<Sample, SAMPLE_FRAMES> g_samples;
        Camera g_camera;
        int g_frameCount = 0;
        bool g_active = false;
        bool g_staticShadowCache = false;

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

    bool Start(bool staticShadowCache) {
        auto* window = static_cast<GLFWwindow*>(Hell::BackEnd::GetWindowPointer());
        if (!window || Hell::BackEnd::GetAPI() != API::OPENGL || !OPENGL_PROFILING) return false;

        g_active = true;
        g_staticShadowCache = staticShadowCache;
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
        GetTimer().TryGetZoneTiming(POINT_SHADOW_ZONE, sample.pointShadowCpuMs, sample.pointShadowGpuMs);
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

        const char* filename = g_staticShadowCache ? "benchmark-cache-on.csv" : "benchmark-cache-off.csv";
        const auto& resolution = Config::GetResolutions().gBuffer;
        std::ofstream report(filename);
        report.imbue(std::locale::classic());
        report << "sample,static_cache,gbuffer_width,gbuffer_height,drawable_width,drawable_height,update_ms,gpu_ms_avg60,"
                  "point_shadow_cpu_ms_avg60,point_shadow_gpu_ms_avg60,scene_items,terrain_draws,point_lights,"
                  "static_shadow_draws,composite_shadow_draws\n";
        report << std::fixed << std::setprecision(4);
        for (size_t i = 0; i < g_samples.size(); ++i) {
            const Sample& sample = g_samples[i];
            report << i + 1 << ',' << g_staticShadowCache << ',' << resolution.x << ',' << resolution.y << ','
                   << Hell::BackEnd::GetDrawableWidth() << ',' << Hell::BackEnd::GetDrawableHeight() << ','
                   << sample.updateMs << ',' << sample.gpuMs << ',' << sample.pointShadowCpuMs << ',' << sample.pointShadowGpuMs << ','
                   << sample.sceneItems << ',' << sample.terrainDraws << ',' << sample.pointLights << ','
                   << sample.staticShadowDraws << ',' << sample.compositeShadowDraws << '\n';
        }
        report.close();
        if (!report) return false;
        std::cout << "Wrote " << SAMPLE_FRAMES << " samples to " << filename << '\n';
        return true;
    }
}
