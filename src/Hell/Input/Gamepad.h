#pragma once

#include <SDL3/SDL_gamepad.h>
#include <glm/vec2.hpp>

namespace Hell::Gamepad {
    struct ButtonState {
        bool down = false;
        bool pressed = false;
    };

    void Init();
    void Update(bool windowFocused);
    void CleanUp();

    glm::vec2 GetLeftStick();
    glm::vec2 GetRightStick();
    ButtonState GetButton(SDL_GamepadButton button);
    ButtonState GetLeftTrigger();
    ButtonState GetRightTrigger();
    void ConsumeButton(SDL_GamepadButton button);
}
