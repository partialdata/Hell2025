#pragma once

#include "Hell/Physics/PhysicsSettings.h"

#include <string>

namespace Config::Physics {

    struct Settings {
        Hell::Physics::Settings simulation;
        float bulletImpactImpulse = 8.0f;
        float shotgunPelletImpactImpulse = 2.5f;
        float meleeImpactImpulse = 8.0f;
        float ragdollImpactTranslationScale = 5.0f;
        float ragdollImpactRotationScale = 0.8f;
    };

    const Settings& GetSettings();
    void SetSettings(const Settings& settings);
    void ResetSettings();

    bool LoadFromDisk();
    bool SaveToDisk();
    const std::string& GetFilePath();
}
