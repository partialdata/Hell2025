#include "Player.h"

#include "Hell/Input.h"
#include "Hell/Input/Gamepad.h"

#include <glm/geometric.hpp>

namespace InputMulti = Hell::InputMulti;
namespace Gamepad = Hell::Gamepad;

namespace Unloved {

namespace {
    Gamepad::ButtonState PadButton(const Player& player, SDL_GamepadButton button) {
        return player.GetViewportIndex() == 0 ? Gamepad::GetButton(button) : Gamepad::ButtonState{};
    }

    constexpr SDL_GamepadButton interactButton = SDL_GAMEPAD_BUTTON_WEST;
    constexpr SDL_GamepadButton acceptButton = SDL_GAMEPAD_BUTTON_SOUTH;
    constexpr SDL_GamepadButton crouchButton = SDL_GAMEPAD_BUTTON_EAST;
    constexpr SDL_GamepadButton weaponButton = SDL_GAMEPAD_BUTTON_NORTH;
}

bool Player::IsKeyDown(unsigned int key) const {
    return InputMulti::KeyDown(m_keyboardIndex, m_mouseIndex, key);
}

bool Player::IsKeyPressed(unsigned int key, bool allowKeyRepeat) const {
    return InputMulti::KeyPressed(m_keyboardIndex, m_mouseIndex, key, allowKeyRepeat);
}

void Player::SampleMotionInput() {
    const glm::vec2 keyboard(
        float(IsKeyDown(m_controls.WALK_RIGHT)) - float(IsKeyDown(m_controls.WALK_LEFT)),
        float(IsKeyDown(m_controls.WALK_FORWARD)) - float(IsKeyDown(m_controls.WALK_BACKWARD)));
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

bool Player::PressedWalkForward(bool repeat) { return IsKeyPressed(m_controls.WALK_FORWARD, repeat); }
bool Player::PressedWalkBackward(bool repeat) { return IsKeyPressed(m_controls.WALK_BACKWARD, repeat); }
bool Player::PressedWalkLeft(bool repeat) { return IsKeyPressed(m_controls.WALK_LEFT, repeat); }
bool Player::PressedWalkRight(bool repeat) { return IsKeyPressed(m_controls.WALK_RIGHT, repeat); }

bool Player::PressedUp(bool repeat) {
    return PressedWalkForward(repeat) || PadButton(*this, SDL_GAMEPAD_BUTTON_DPAD_UP).pressed;
}

bool Player::PressedDown(bool repeat) {
    return PressedWalkBackward(repeat) || PadButton(*this, SDL_GAMEPAD_BUTTON_DPAD_DOWN).pressed;
}

bool Player::PressedLeft(bool repeat) {
    return PressedWalkLeft(repeat) || PadButton(*this, SDL_GAMEPAD_BUTTON_DPAD_LEFT).pressed;
}

bool Player::PressedRight(bool repeat) {
    return PressedWalkRight(repeat) || PadButton(*this, SDL_GAMEPAD_BUTTON_DPAD_RIGHT).pressed;
}

void Player::ConsumeInteract() {
    InputMulti::ConsumeKey(m_keyboardIndex, m_mouseIndex, m_controls.INTERACT);
    if (m_viewportIndex == 0) {
        Gamepad::ConsumeButton(interactButton);
        Gamepad::ConsumeButton(acceptButton);
    }
}

bool Player::PressedInteract() {
    const bool inInventory = InventoryIsOpen() || ShopInventoryIsOpen();
    return IsKeyPressed(m_controls.INTERACT) || PadButton(*this, inInventory ? acceptButton : interactButton).pressed;
}

bool Player::PressingInteract() {
    return IsKeyDown(m_controls.INTERACT) || PadButton(*this, interactButton).down;
}

bool Player::PressedFire() {
    return IsKeyPressed(m_controls.FIRE) || (m_viewportIndex == 0 && Gamepad::GetRightTrigger().pressed);
}

bool Player::PressingFire() {
    return IsKeyDown(m_controls.FIRE) || (m_viewportIndex == 0 && Gamepad::GetRightTrigger().down);
}

bool Player::PressedADS() {
    return IsKeyPressed(m_controls.ADS) || (m_viewportIndex == 0 && Gamepad::GetLeftTrigger().pressed);
}

bool Player::PressingADS() {
    return IsKeyDown(m_controls.ADS) || (m_viewportIndex == 0 && Gamepad::GetLeftTrigger().down);
}

bool Player::PressedReload() {
    return IsKeyPressed(m_controls.RELOAD) || PadButton(*this, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER).pressed;
}

bool Player::PressingRun() {
    return IsKeyDown(m_controls.RUN) || PadButton(*this, SDL_GAMEPAD_BUTTON_LEFT_STICK).down;
}

bool Player::PressedRun() {
    return IsKeyPressed(m_controls.RUN) || PadButton(*this, SDL_GAMEPAD_BUTTON_LEFT_STICK).pressed;
}

bool Player::PressingJump() {
    return IsKeyDown(m_controls.JUMP) || PadButton(*this, acceptButton).down;
}

bool Player::PressingCrouch() {
    return IsKeyDown(m_controls.CROUCH) || PadButton(*this, crouchButton).down;
}

bool Player::PressedCrouch() {
    return IsKeyPressed(m_controls.CROUCH) || PadButton(*this, crouchButton).pressed;
}

bool Player::PressedNextWeapon() {
    return IsKeyPressed(m_controls.NEXT_WEAPON) || PadButton(*this, weaponButton).pressed;
}

bool Player::PressedMelee() {
    return IsKeyPressed(m_controls.MELEE) || PadButton(*this, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER).pressed;
}

bool Player::PressedFlashlight() {
    return IsKeyPressed(m_controls.FLASHLIGHT) || PadButton(*this, SDL_GAMEPAD_BUTTON_RIGHT_STICK).pressed;
}

bool Player::PressedToggleInventory() {
    const bool inInventory = InventoryIsOpen() || IsInShop();
    return IsKeyPressed(m_controls.TOGGLE_INVENTORY) ||
        PadButton(*this, SDL_GAMEPAD_BUTTON_START).pressed ||
        (inInventory && PadButton(*this, crouchButton).pressed);
}

bool Player::PressedInventoryExamine() {
    return IsKeyPressed(HELL_KEY_F) || PadButton(*this, interactButton).pressed;
}

bool Player::PressedInventoryDiscard() {
    return IsKeyPressed(HELL_KEY_G) || PadButton(*this, weaponButton).pressed;
}

bool Player::PressedWeaponMiscFunction() { return IsKeyDown(m_controls.MISC_WEAPON_FUNCTION); }
bool Player::PressedEscape() { return IsKeyPressed(m_controls.ESCAPE); }
bool Player::PressedFullscreen() { return IsKeyPressed(m_controls.DEBUG_FULLSCREEN); }
bool Player::PressedOne() { return IsKeyPressed(m_controls.DEBUG_ONE); }
bool Player::PressedTwo() { return IsKeyPressed(m_controls.DEBUG_TWO); }
bool Player::PressedThree() { return IsKeyPressed(m_controls.DEBUG_THREE); }
bool Player::PressedFour() { return IsKeyPressed(m_controls.DEBUG_FOUR); }

void Player::SetKeyboardIndex(int32_t index) { m_keyboardIndex = index; }
void Player::SetMouseIndex(int32_t index) { m_mouseIndex = index; }

} // namespace Unloved
