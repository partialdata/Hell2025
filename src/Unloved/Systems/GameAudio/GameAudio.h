#pragma once

#include <glm/vec3.hpp>

namespace Unloved::GameAudio {
    void BeginFrame();
    void Update();

    void PlayGlassHitAudio();
    void PlayFootstepIndoorAudio();
    void PlayFootstepOutdoorAudio();
    void TryPlayFleshImpactAudio();
    void PlaySpiderLegSnap(const glm::vec3& position);
    void PlaySpiderLanding(const glm::vec3& position);
}
