#include "Player.h"

#include "Hell/Input/Gamepad.h"
#include "Hell/Input/InputMulti.h"
#include "Hell/Input/keycodes.h"

#include <glm/geometric.hpp>

namespace InputMulti = Hell::InputMulti;
namespace Gamepad = Hell::Gamepad;

namespace Unloved {

namespace {
    struct ActionBinding {
        unsigned int key = 0;
        SDL_GamepadButton button = SDL_GAMEPAD_BUTTON_INVALID;
        SDL_GamepadAxis trigger = SDL_GAMEPAD_AXIS_INVALID;
    };

    constexpr ActionBinding GetBinding(PlayerAction action) {
        switch (action) {
            case PlayerAction::NavigateUp:      return {HELL_KEY_W, SDL_GAMEPAD_BUTTON_DPAD_UP};
            case PlayerAction::NavigateDown:    return {HELL_KEY_S, SDL_GAMEPAD_BUTTON_DPAD_DOWN};
            case PlayerAction::NavigateLeft:    return {HELL_KEY_A, SDL_GAMEPAD_BUTTON_DPAD_LEFT};
            case PlayerAction::NavigateRight:   return {HELL_KEY_D, SDL_GAMEPAD_BUTTON_DPAD_RIGHT};
            case PlayerAction::Interact:        return {HELL_KEY_E, SDL_GAMEPAD_BUTTON_WEST};
            case PlayerAction::Fire:            return {.key = HELL_MOUSE_LEFT, .trigger = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER};
            case PlayerAction::Aim:             return {.key = HELL_MOUSE_RIGHT, .trigger = SDL_GAMEPAD_AXIS_LEFT_TRIGGER};
            case PlayerAction::Reload:          return {HELL_KEY_R, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER};
            case PlayerAction::Run:             return {HELL_KEY_LEFT_SHIFT, SDL_GAMEPAD_BUTTON_LEFT_STICK};
            case PlayerAction::Jump:            return {HELL_KEY_SPACE, SDL_GAMEPAD_BUTTON_SOUTH};
            case PlayerAction::Crouch:          return {HELL_KEY_WIN_CONTROL, SDL_GAMEPAD_BUTTON_EAST};
            case PlayerAction::NextWeapon:      return {HELL_KEY_Q, SDL_GAMEPAD_BUTTON_NORTH};
            case PlayerAction::Melee:           return {HELL_KEY_V, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER};
            case PlayerAction::Flashlight:      return {HELL_KEY_F, SDL_GAMEPAD_BUTTON_RIGHT_STICK};
            case PlayerAction::WeaponSpecial:   return {HELL_KEY_T};
            case PlayerAction::ToggleInventory: return {HELL_KEY_WIN_TAB, SDL_GAMEPAD_BUTTON_START};
            case PlayerAction::MenuBack:        return {.button = SDL_GAMEPAD_BUTTON_EAST};
            case PlayerAction::MenuConfirm:     return {HELL_KEY_E, SDL_GAMEPAD_BUTTON_SOUTH};
            case PlayerAction::ExamineItem:     return {HELL_KEY_F, SDL_GAMEPAD_BUTTON_WEST};
            case PlayerAction::DiscardItem:     return {HELL_KEY_G, SDL_GAMEPAD_BUTTON_NORTH};
        }
        return {};
    }

    Gamepad::ButtonState ReadPadBinding(const ActionBinding& binding) {
        if (binding.trigger == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) return Gamepad::GetRightTrigger();
        if (binding.trigger == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) return Gamepad::GetLeftTrigger();
        return Gamepad::GetButton(binding.button);
    }
}

bool Player::IsKeyDown(unsigned int key) const {
    return InputMulti::KeyDown(m_keyboardIndex, m_mouseIndex, key);
}

bool Player::PressedAction(PlayerAction action, bool allowKeyRepeat) const {
    const ActionBinding binding = GetBinding(action);
    return (binding.key && InputMulti::KeyPressed(m_keyboardIndex, m_mouseIndex, binding.key, allowKeyRepeat)) ||
           (m_viewportIndex == 0 && ReadPadBinding(binding).pressed);
}

bool Player::HoldingAction(PlayerAction action) const {
    const ActionBinding binding = GetBinding(action);
    return (binding.key && IsKeyDown(binding.key)) ||
           (m_viewportIndex == 0 && ReadPadBinding(binding).down);
}

void Player::ConsumeInteract() {
    // Consume both bindings because a shop transition can change the action within this update.
    constexpr auto interact = GetBinding(PlayerAction::Interact);
    constexpr auto confirm = GetBinding(PlayerAction::MenuConfirm);
    InputMulti::ConsumeKey(m_keyboardIndex, m_mouseIndex, interact.key);
    if (m_viewportIndex == 0) {
        Gamepad::ConsumeButton(interact.button);
        Gamepad::ConsumeButton(confirm.button);
    }
}

void Player::SampleMotionInput() {
    const glm::vec2 keyboard(
        float(IsKeyDown(GetBinding(PlayerAction::NavigateRight).key)) - float(IsKeyDown(GetBinding(PlayerAction::NavigateLeft).key)),
        float(IsKeyDown(GetBinding(PlayerAction::NavigateUp).key)) - float(IsKeyDown(GetBinding(PlayerAction::NavigateDown).key)));
    const bool useGamepad = m_viewportIndex == 0;
    const glm::vec2 moveStick = useGamepad ? Gamepad::GetLeftStick() : glm::vec2(0.0f);
    m_motionInput.movement = keyboard != glm::vec2(0.0f)
        ? glm::normalize(keyboard)
        : glm::vec2(moveStick.x, -moveStick.y);
    m_motionInput.mouseDelta = glm::vec2(InputMulti::GetMouseXOffset(m_mouseIndex), InputMulti::GetMouseYOffset(m_mouseIndex));
    m_motionInput.lookStick = useGamepad ? Gamepad::GetRightStick() : glm::vec2(0.0f);
}

bool Player::PressingWalkForward() { return m_motionInput.movement.y > 0.0f; }
bool Player::PressingWalkBackward() { return m_motionInput.movement.y < 0.0f; }
bool Player::PressingWalkLeft() { return m_motionInput.movement.x < 0.0f; }
bool Player::PressingWalkRight() { return m_motionInput.movement.x > 0.0f; }

void Player::SetKeyboardIndex(int32_t index) { m_keyboardIndex = index; }
void Player::SetMouseIndex(int32_t index) { m_mouseIndex = index; }

} // namespace Unloved
