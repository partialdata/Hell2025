/*

███    █▄  ███▄▄▄▄    ▄█        ▄██████▄   ▄█    █▄     ▄████████ ████████▄
███    ███ ███▀▀▀██▄ ███       ███    ███ ███    ███   ███    ███ ███   ▀███
███    ███ ███   ███ ███       ███    ███ ███    ███   ███    █▀  ███    ███
███    ███ ███   ███ ███       ███    ███ ███    ███  ▄███▄▄▄     ███    ███
███    ███ ███   ███ ███       ███    ███ ███    ███ ▀▀███▀▀▀     ███    ███
███    ███ ███   ███ ███       ███    ███ ███    ███   ███    █▄  ███    ███N
███    ███ ███   ███ ███▌    ▄ ███    ███ ███    ███   ███    ███ ███   ▄███
████████▀   ▀█   █▀  █████▄▄██  ▀██████▀   ▀██████▀    ██████████ ████████▀

*/

#include "Hell/Backend/BackEnd.h"
#include "Hell/Logging.h"
#include "Hell/Profiling/CPUProfiler.h"
#include "Hell/Render/API/Vulkan/Managers/vk_swapchain_manager.h"

#include "Unloved/Unloved.h"
#include "Unloved/Render/API/Vulkan/VK_renderer.h"
#include "Unloved/Render/RenderBenchmark.h"
#include "StandaloneScene.h"
#include "sandbox/RayTracingRoom/VulkanRayTracingRoom.h"

#include <GLFW/glfw3.h>
#include <chrono>
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    namespace Benchmark = Unloved::RenderBenchmark;
    using Clock = std::chrono::steady_clock;

    const std::string_view mode = argc > 1 ? argv[1] : "";
    if (argc == 2 && (mode == "--raytracing-room" || mode == "--raytracing-room-preview")) {
        return RunVulkanRayTracingRoom(mode == "--raytracing-room-preview");
    }
    if (argc == 2 && mode == "--standalone-scene") {
        return RunStandaloneScene("res/scenes/standalone-room.json", {
            .title = "Hell | Standalone Room",
            .windowedWidth = 960,
            .windowedHeight = 540,
            .loadAssets = false,
        });
    }
    const bool benchmarkMode = mode == "--benchmark-cache-on" || mode == "--benchmark-cache-off";
    const bool benchmarkFlashlight = argc == 3 && std::string_view(argv[2]) == "--benchmark-flashlight";
    const bool benchmarkRequested = benchmarkMode && (argc == 2 || benchmarkFlashlight);
    const bool vulkanSmoke = argc == 2 && mode == "--vulkan-smoke";
    const bool useVulkan = vulkanSmoke || (argc == 2 && mode == "--vulkan");
    if (argc > 1 && !benchmarkRequested && !useVulkan) {
        std::cerr << "Usage: Hell2025.exe [--standalone-scene | --vulkan | --vulkan-smoke | --raytracing-room | --raytracing-room-preview | --benchmark-cache-on | --benchmark-cache-off]\n"
                  << "Add --benchmark-flashlight to a benchmark mode to hold the flashlight on.\n";
        return 1;
    }

    std::cout << "\x1B[2J\x1B[H";
    std::cout << "We are all alone on life's journey, held captive by the limitations of human consciousness.\n";

    // Engine Init
    auto startup = Unloved::GetEngineStartupSettings();
    if (useVulkan) {
        startup.api = API::VULKAN;
        startup.title = "Unloved | Vulkan";
    }
    if (vulkanSmoke) {
        startup.windowedWidth = 960;
        startup.windowedHeight = 540;
    }
    if (!Hell::BackEnd::Init(startup)) {
        return -1;
    }

    // Game Init
    if (!Unloved::Init()) {
        Hell::BackEnd::CleanUp();
        return -1;
    }

    if (benchmarkRequested && !Benchmark::Start(mode == "--benchmark-cache-on", benchmarkFlashlight)) {
        std::cerr << "The benchmark requires the OpenGL profiler and a game window.\n";
        Unloved::CleanUp();
        Hell::BackEnd::CleanUp();
        return 1;
    }

    // Program loop
    bool benchmarkFinished = false;
    constexpr uint32_t smokeFramesBeforeResize = 10;
    constexpr uint32_t smokeFramesAfterResize = 20;
    const VkExtent2D initialExtent = vulkanSmoke ? VulkanSwapchainManager::GetSwapchainExtent() : VkExtent2D{};
    uint32_t lastOriginalSizeFrame = 0;
    bool smokeResizeRequested = false;
    bool vulkanSmokeFinished = false;
    const auto smokeDeadline = Clock::now() + std::chrono::minutes(2);
    while (Hell::BackEnd::WindowIsOpen() && !benchmarkFinished &&
           (!useVulkan || !VulkanRenderer::HasFrameSubmissionFailed()) &&
           (!vulkanSmoke || (!vulkanSmokeFinished && Clock::now() < smokeDeadline))) {
        ProfilerCPUFrame();

        Hell::BackEnd::BeginFrame();

        Unloved::BeginFrame();
        const bool recordFrame = benchmarkRequested && Unloved::GetProgramState() == ProgramState::GAME;
        const auto updateStart = recordFrame ? Clock::now() : Clock::time_point{};
        Unloved::Update();
        const double updateMs = recordFrame ? std::chrono::duration<double, std::milli>(Clock::now() - updateStart).count() : 0.0;
        Unloved::Render();
        Unloved::EndFrame();

        Hell::BackEnd::EndFrame();

        if (recordFrame) benchmarkFinished = Benchmark::CaptureFrame(updateMs);
        if (vulkanSmoke) {
            const uint32_t presented = VulkanRenderer::GetPresentedGameFrameCount();
            const VkExtent2D extent = VulkanSwapchainManager::GetSwapchainExtent();
            if (!smokeResizeRequested && presented >= smokeFramesBeforeResize) {
                lastOriginalSizeFrame = presented;
                glfwSetWindowSize(static_cast<GLFWwindow*>(Hell::BackEnd::GetWindowPointer()), 1280, 720);
                smokeResizeRequested = true;
            }
            else if (smokeResizeRequested && (extent.width != initialExtent.width || extent.height != initialExtent.height)) {
                vulkanSmokeFinished = presented - lastOriginalSizeFrame >= smokeFramesAfterResize;
            }
            else if (smokeResizeRequested) {
                lastOriginalSizeFrame = presented;
            }
        }
    }

    const bool reportOk = !benchmarkRequested || (benchmarkFinished && Benchmark::WriteReport());
    const bool vulkanSmokeOk = !vulkanSmoke || vulkanSmokeFinished;
    // Clean Up
    Unloved::CleanUp();
    Hell::BackEnd::CleanUp();

    if (!reportOk) std::cerr << "The benchmark ended before a complete report could be written.\n";
    if (vulkanSmoke) {
        std::cout << "Vulkan smoke test presented " << VulkanRenderer::GetPresentedGameFrameCount()
                  << " campaign frames, " << VulkanRenderer::GetPresentedGameFrameCount() - lastOriginalSizeFrame
                  << " after requesting a resize.\n";
        if (!vulkanSmokeOk) std::cerr << "Vulkan smoke test did not finish the resize check.\n";
    }
    return reportOk && vulkanSmokeOk && (!useVulkan || !VulkanRenderer::HasFrameSubmissionFailed()) ? 0 : 1;
}
