#pragma once

#include <cstdint>

namespace Hell::Physics {
    struct Settings {
        bool gravityEnabled = true;
        uint32_t substeps = 4;
        // Multipliers applied to the authored iteration counts of new ragdolls.
        uint32_t positionIterations = 1;
        uint32_t velocityIterations = 1;
        float defaultMaterialStaticFriction = 1.0f;
        float defaultMaterialDynamicFriction = 0.85f;
        float defaultMaterialRestitution = 0.0f;
    };
}
