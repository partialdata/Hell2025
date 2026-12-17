#include "Player.h"

#include "Hell/Input.h"
#include "Hell/Math/Math.h"
#include "Hell/ResourceManagement/Types/SkinnedModel.h"

#include "Unloved/Debug/Debug.h"
#include "Unloved/Session/Session.h"
#include "Unloved/EditorSession/EditorSession.h"

#include <glm/gtc/noise.hpp>

#include <cmath>

namespace Input = Hell::Input;

namespace Unloved {

namespace {
    bool IsInvertibleCameraMatrix(const glm::mat4& matrix) {
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) {
                if (!std::isfinite(matrix[column][row])) return false;
            }
        }
        const float determinant = glm::determinant(matrix);
        return std::isfinite(determinant) && determinant != 0.0f;
    }

    glm::mat4 GetWeaponViewOffset(SkinnedGameObject* viewWeapon) {
        const glm::mat4 identity(1.0f);
        SkinnedModel* model = viewWeapon ? viewWeapon->GetSkinnedModel() : nullptr;
        if (!model || model->GetNodeIndex("camera") < 0) return identity;

        const glm::mat4& bindTransform = viewWeapon->GetLocalBindTransformByNodeName("camera");
        if (!IsInvertibleCameraMatrix(bindTransform)) return identity;

        glm::mat4 offset = viewWeapon->GetNodeModelSpaceMatrix("camera") * glm::inverse(bindTransform);
        // Keep the animated orientation while ignoring translation from the weapon rig.
        offset[3].x = 0.0f;
        offset[3].y = 0.0f;
        offset[3].z = 0.0f;
        return IsInvertibleCameraMatrix(offset) ? offset : identity;
    }
}

void Player::UpdateHeadBob(float deltaTime) {
    if (!HasControl()) return;

    bool pressingMoveKey = PressingWalkLeft() || PressingWalkRight() || PressingWalkForward() || PressingWalkBackward();

    if (!CameraIsUnderwater() && !IsWading() && pressingMoveKey) {

        m_headBobTime += deltaTime;

        float frequency = 14.4f;
        if (IsCrouching()) {
            frequency *= 0.75f;
        }
        else if (IsRunning()) {
            frequency *= 1.1f;
        }

        float bobIntensity = 0.05f;
        float noiseIntensity = 0.02f;
        m_bobOffsetY = glm::sin(m_headBobTime * frequency) * bobIntensity;
        m_bobOffsetX = glm::sin(m_headBobTime * frequency * 0.5f) * (bobIntensity * 0.5f);
        float noiseOffsetY = glm::perlin(glm::vec2(m_headBobTime * 0.1f, 0.0f)) * noiseIntensity;
        float noiseOffsetX = glm::perlin(glm::vec2(0.0f, m_headBobTime * 0.1f)) * noiseIntensity;
        m_headBob = glm::vec3(m_bobOffsetX + noiseOffsetX, m_bobOffsetY + noiseOffsetY, 0.0f);
    }
    else {
        // TODO: find the values that make a footstep always play on the first step u take
        m_headBobTime = Hell::Math::InterpTo(m_headBobTime, 0.2f, deltaTime, 10);
        m_headBob.x = Hell::Math::InterpTo(m_headBob.x, 0.0f, deltaTime, 10);
        m_headBob.y = Hell::Math::InterpTo(m_headBob.y, 0.0f, deltaTime, 10);
        m_headBob.z = Hell::Math::InterpTo(m_headBob.z, 0.0f, deltaTime, 10);
        m_bobOffsetX = Hell::Math::InterpTo(m_bobOffsetX, 0.0f, deltaTime, 10);
        m_bobOffsetY = Hell::Math::InterpTo(m_bobOffsetY, 0.0f, deltaTime, 10);
    }
}

void Player::UpdateBreatheBob(float deltaTime) {
    if (Hell::Math::IsNan(GetCameraUp()) || Hell::Math::IsNan(GetCameraRight())) return;

    m_breatheBobTime += deltaTime;

    m_breatheBobTime = 0;

    float breathSpeed = 0.5f;
    float horizontalBreathIntensity = 0.00025f;
    float verticalBreathIntensity = 0.002f;
    float noiseIntensity = 0.00f;

    float breathOffsetX = glm::sin(m_breatheBobTime * breathSpeed * glm::two_pi<float>()) * horizontalBreathIntensity;
    float breathOffsetY = glm::sin(m_breatheBobTime * breathSpeed * glm::two_pi<float>() * 0.5f) * verticalBreathIntensity;

    float noiseOffsetX = glm::perlin(glm::vec2(m_breatheBobTime * 0.05f, 0.0f)) * noiseIntensity;
    float noiseOffsetY = glm::perlin(glm::vec2(0.0f, m_breatheBobTime * 0.05f)) * noiseIntensity;

    m_breatheBob = GetCameraUp() * (breathOffsetY + noiseOffsetY);
    m_breatheBob += GetCameraRight() * glm::vec3(breathOffsetX + noiseOffsetX);
}

void Player::UpdateCamera(float deltaTime) {
    // Mouse input is a displacement. Stick input is an angular speed.
    if (EditorSession::IsInactive() && m_controlEnabled) {
        const glm::vec2& mouse = m_motionInput.mouseDelta;
        const glm::vec2& stick = m_motionInput.lookStick;
        constexpr glm::vec2 turnSpeed(3.2f, 2.5f);
        const glm::vec2 stickDelta = stick * glm::length(stick) * turnSpeed * deltaTime;
        m_camera.AddPitch(-mouse.y * m_mouseSensitivity - stickDelta.y);
        m_camera.AddYaw(mouse.x * m_mouseSensitivity - stickDelta.x);
    }

    // Height
    float crouchDownSpeed = 17.5f;
    float viewHeightTarget = m_crouching ? m_viewHeightCrouching : m_viewHeightStanding;
    m_currentViewHeight = Hell::Math::InterpTo(m_currentViewHeight, viewHeightTarget, deltaTime, crouchDownSpeed);

    if (!IsPlayingPiano()) {
        if (Input::KeyDown(HELL_KEY_EQUAL)) {
            m_cameraHeightModifier += 1.0f * deltaTime;
        }
        if (Input::KeyDown(HELL_KEY_MINUS)) {
            m_cameraHeightModifier -= 1.0f * deltaTime;
        }
        if (Input::KeyDown(HELL_KEY_BACKSPACE)) {
            m_cameraHeightModifier = 0.0f;
        }
    }

    const glm::vec3 position = GetFootPosition() +
        glm::vec3(0.0f, m_currentViewHeight + m_cameraHeightModifier, 0.0f) + m_headBob + m_breatheBob;
    const glm::mat4 viewOffset = GetCurrentWeaponInfo()
        ? GetWeaponViewOffset(GetViewWeaponSkinnedGameObject()) : glm::mat4(1.0f);
    m_camera.SetPosition(position, viewOffset);

    // Walk tilt
    const float walkSpeed = 5.0f;
    const float maxTilt = 0.005f; // Radians
    const float noiseScale = 0.4f;

    if (IsGrounded() && m_currentSpeed > 0.1f) {
        m_walkTiltTimer += deltaTime * walkSpeed;
    }
    else {
        m_walkTiltTimer = glm::mix(m_walkTiltTimer, 0.0f, deltaTime * 2.0f); // Smoothly settle back to 0 when idle
    }

    float baseSway = std::sin(m_walkTiltTimer) * maxTilt;
    float noise = glm::perlin(glm::vec2(m_walkTiltTimer * 0.5f, 1.0f)) * (maxTilt * noiseScale); // 0.5f makes the noise frequency different from the sine
    float movementFactor = glm::clamp(m_currentSpeed / 5.0f, 0.0f, 1.0f); // Scale by speed (more tilt the faster you move)
    float cameraRoll = (baseSway + noise) * movementFactor;

    Transform tilt;
    tilt.rotation.y = cameraRoll * 0.1f;
    tilt.rotation.z = cameraRoll;

    //std::cout << "m_walkTiltTimer: " << m_walkTiltTimer << "\n";
    //std::cout << "cameraRoll:      " << cameraRoll << "\n";
    //std::cout << "noise:           " << noise << "\n";
    //std::cout << "noise:           " << noise << "\n";
    //std::cout << "\n";

    // Death cam
    if (!IsAlive()) {
        Ragdoll* ragdoll = GetRagdoll();
        if (ragdoll) {
            glm::mat4 headMatrix = ragdoll->GetRigidWorldTransform("head");
            m_deathCamViewMatrix = glm::inverse(headMatrix);
        }
    }
}

} // namespace Unloved
