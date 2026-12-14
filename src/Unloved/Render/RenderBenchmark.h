#pragma once

namespace Unloved {
    struct Camera;
}

namespace Unloved::RenderBenchmark {
    inline constexpr char POINT_SHADOW_ZONE[] = "Benchmark point-light shadows";

    bool Start(bool staticShadowCache, bool flashlight);
    bool IsActive();
    bool IsSceneFrozen();
    Camera* GetCamera();
    void MarkDynamicShadowBounds();

    bool CaptureFrame(double updateMilliseconds);
    bool WriteReport();
}
