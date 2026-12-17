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

#include "Unloved/Unloved.h"
#include "Unloved/Render/RenderBenchmark.h"
#include "StandaloneScene.h"

#include <chrono>
#include <iostream>
#include <string_view>

#define GLM_FORCE_DEPTH_ZERO_TO_ONE

int main(int argc, char** argv) {
    namespace Benchmark = Unloved::RenderBenchmark;
    using Clock = std::chrono::steady_clock;

    const std::string_view mode = argc > 1 ? argv[1] : "";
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
    if (argc > 1 && !benchmarkRequested) {
        std::cerr << "Usage: Hell2025.exe [--standalone-scene | --benchmark-cache-on | --benchmark-cache-off]\n"
                  << "Add --benchmark-flashlight to a benchmark mode to hold the flashlight on.\n";
        return 1;
    }

    std::cout << "\x1B[2J\x1B[H";
    std::cout << "We are all alone on life's journey, held captive by the limitations of human consciousness.\n";

    // Engine Init
    if (!Hell::BackEnd::Init(Unloved::GetEngineStartupSettings())) {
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
    while (Hell::BackEnd::WindowIsOpen() && !benchmarkFinished) {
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
    }

    const bool reportOk = !benchmarkRequested || (benchmarkFinished && Benchmark::WriteReport());
    // Clean Up
    Unloved::CleanUp();
    Hell::BackEnd::CleanUp();

    if (!reportOk) std::cerr << "The benchmark ended before a complete report could be written.\n";
    return reportOk ? 0 : 1;
}
