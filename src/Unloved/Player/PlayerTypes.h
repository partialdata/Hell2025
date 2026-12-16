#pragma once

#include <glm/vec2.hpp>

namespace Unloved {
    enum class PlayerAction {
        NavigateUp,
        NavigateDown,
        NavigateLeft,
        NavigateRight,
        Interact,
        Fire,
        Aim,
        Reload,
        Run,
        Jump,
        Crouch,
        NextWeapon,
        Melee,
        Flashlight,
        WeaponSpecial,
        ToggleInventory,
        MenuBack,
        MenuConfirm,
        ExamineItem,
        DiscardItem,
    };

    struct PlayerMotionInput {
        // X is right and Y is forward.
        glm::vec2 movement{0.0f};
        glm::vec2 mouseDelta{0.0f};  // Mouse displacement accumulated this frame.
        glm::vec2 lookStick{0.0f};   // Stick deflection used to calculate a turn rate.
    };
}

struct WaterState {
    float heightBeneathWater = 0;
    float heightAboveWater = 0;

    bool cameraUnderWater = false;
    bool feetUnderWater = false;
    bool wading = false;
    bool swimming = false;

    bool cameraUnderWaterPrevious = false;
    bool feetUnderWaterPrevious = false;
    bool wadingPrevious = true;
    bool swimmingPrevious = true;
};
