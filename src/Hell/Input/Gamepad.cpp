#include "Gamepad.h"

#include "Hell/Logging.h"

#include <SDL3/SDL.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>

namespace Hell::Gamepad {
    namespace {
        struct FrameState {
            std::array<ButtonState, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
            glm::vec2 leftStick{0.0f};
            glm::vec2 rightStick{0.0f};
            ButtonState leftTrigger;
            ButtonState rightTrigger;
        };

        SDL_Gamepad* g_gamepad = nullptr;
        FrameState g_frame;
        std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> g_consumed{};
        bool g_initialized = false;
        bool g_findGamepad = true;
        bool g_hasPreviousSample = false;

        void OpenFirstGamepad() {
            int count = 0;
            SDL_JoystickID* ids = SDL_GetGamepads(&count);
            for (int index = 0; index < count && !g_gamepad; ++index) {
                g_gamepad = SDL_OpenGamepad(ids[index]);
            }
            SDL_free(ids);

            if (g_gamepad) {
                const char* name = SDL_GetGamepadName(g_gamepad);
                Logging::Init() << "Gamepad assigned to Player 1: " << (name ? name : "Unknown") << "\n";
            }
        }

        glm::vec2 ReadStick(SDL_GamepadAxis horizontal, SDL_GamepadAxis vertical, float deadZone) {
            constexpr float axisMax = static_cast<float>(SDL_JOYSTICK_AXIS_MAX);
            const glm::vec2 stick(SDL_GetGamepadAxis(g_gamepad, horizontal) / axisMax,
                                  SDL_GetGamepadAxis(g_gamepad, vertical) / axisMax);
            const float magnitude = glm::length(stick);
            if (magnitude <= deadZone) return glm::vec2(0.0f);

            const float power = (std::min(magnitude, 1.0f) - deadZone) / (1.0f - deadZone);
            return (stick / magnitude) * power;
        }

        ButtonState ReadButton(bool down, ButtonState previous) {
            return {down, down && !previous.down && g_hasPreviousSample};
        }

        ButtonState ReadTrigger(SDL_GamepadAxis axis, ButtonState previous) {
            // Use separate press and release thresholds to avoid chatter.
            constexpr int pressThreshold = SDL_JOYSTICK_AXIS_MAX / 5;
            constexpr int releaseThreshold = SDL_JOYSTICK_AXIS_MAX / 8;
            const int threshold = previous.down ? releaseThreshold : pressThreshold;
            return ReadButton(SDL_GetGamepadAxis(g_gamepad, axis) >= threshold, previous);
        }
    }

    void Init() {
        g_initialized = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        if (!g_initialized) {
            Logging::Warning() << "Could not initialize SDL gamepad input: " << SDL_GetError() << "\n";
        }
    }

    void Update(bool windowFocused) {
        if (!g_initialized) return;

        // GLFW owns the game window. SDL only handles controller devices.
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_GAMEPAD_ADDED || event.type == SDL_EVENT_GAMEPAD_REMAPPED) {
                g_findGamepad = true;
            }
        }

        if (g_gamepad && !SDL_GamepadConnected(g_gamepad)) {
            SDL_CloseGamepad(g_gamepad);
            g_gamepad = nullptr;
            g_hasPreviousSample = false;
            g_frame = {};
            g_findGamepad = true;
        }
        if (!g_gamepad && g_findGamepad) {
            OpenFirstGamepad();
        }
        g_findGamepad = false;
        g_consumed.fill(false);

        if (!g_gamepad || !windowFocused) {
            g_frame = {};
            g_hasPreviousSample = false;
            return;
        }

        for (size_t index = 0; index < g_frame.buttons.size(); ++index) {
            const auto button = static_cast<SDL_GamepadButton>(index);
            g_frame.buttons[index] = ReadButton(SDL_GetGamepadButton(g_gamepad, button), g_frame.buttons[index]);
        }
        g_frame.leftStick = ReadStick(SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, 0.18f);
        g_frame.rightStick = ReadStick(SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, 0.15f);
        g_frame.leftTrigger = ReadTrigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, g_frame.leftTrigger);
        g_frame.rightTrigger = ReadTrigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, g_frame.rightTrigger);
        g_hasPreviousSample = true;
    }

    void CleanUp() {
        if (g_gamepad) {
            SDL_CloseGamepad(g_gamepad);
            g_gamepad = nullptr;
        }
        if (g_initialized) {
            SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
            g_initialized = false;
        }
        g_frame = {};
        g_consumed.fill(false);
        g_hasPreviousSample = false;
        g_findGamepad = true;
    }

    glm::vec2 GetLeftStick() { return g_frame.leftStick; }
    glm::vec2 GetRightStick() { return g_frame.rightStick; }
    ButtonState GetLeftTrigger() { return g_frame.leftTrigger; }
    ButtonState GetRightTrigger() { return g_frame.rightTrigger; }

    ButtonState GetButton(SDL_GamepadButton button) {
        if (button < 0 || button >= SDL_GAMEPAD_BUTTON_COUNT || g_consumed[button]) return {};
        return g_frame.buttons[button];
    }

    void ConsumeButton(SDL_GamepadButton button) {
        if (button >= 0 && button < SDL_GAMEPAD_BUTTON_COUNT) g_consumed[button] = true;
    }
}
