#include "Kangaroo.h"
#include "Hell/Math/Easing.h"
#include "Hell/Physics/Physics.h"
#include <glm/gtc/quaternion.hpp>
#include "Unloved/Systems/Pathfinding/AStarMap.h"

namespace Unloved {

    void Kangaroo::GoToTarget(glm::vec3 targetPosition) {
        m_targetPosition = targetPosition;

        if (m_animationState == KanagarooAnimationState::IDLE) {
            m_animationState = KanagarooAnimationState::IDLE_TO_HOP;
            PlayAnimation("Kangaroo_IdleToHop", 1.0f);
        }
    }

    void Kangaroo::UpdateMovementLogic(float deltaTime) {
        CharacterController* characterController = GetCharacterController();
        Unloved::SkinnedGameObject* skinnedGameObject = GetSkinnedGameObject();

        if (!characterController) return;
        if (!skinnedGameObject) return;

        glm::vec3 displacement(0.0f);
        const bool isMoving = m_animationState == KanagarooAnimationState::HOP ||
                              m_animationState == KanagarooAnimationState::IDLE_TO_HOP ||
                              m_animationState == KanagarooAnimationState::BITE;

        while (isMoving && HasValidPath()) {
            const Cell* next = m_aStar.m_finalPath[m_nextPathCell];
            const glm::ivec2 waypoint(next->x, next->y);
            const glm::vec3 planarPosition(m_position.x, 0.0f, m_position.z);
            const glm::vec3 offset = AStarMap::GetWorldSpaceCellCenter(waypoint) - planarPosition;
            const float distance = glm::length(offset);
            if (distance <= 0.025f) {
                ++m_nextPathCell;
                SelectPathWaypoint(waypoint);
                continue;
            }

            const glm::vec3 targetForward = offset / distance;
            const float alpha = glm::clamp(2.5f * deltaTime, 0.0f, 1.0f);
            const glm::vec3 forward = glm::mix(m_forward, targetForward, alpha);
            m_forward = glm::dot(forward, forward) > 0.0001f ? glm::normalize(forward) : targetForward;

            float speed = 7.5f;
            if (m_animationState == KanagarooAnimationState::BITE) {
                const float t = glm::clamp(m_timeSinceBiteBegan / 1.5f, 0.0f, 1.0f);
                speed *= 1.0f - Hell::Easing::EaseOut(t, 3.0f);
            }
            displacement = targetForward * glm::min(speed * deltaTime, distance);
            break;
        }


        // Gravity
        if (m_grounded) {
            m_yVelocity = -3.5f; // Keep the player on the ground
        }
        else {
            float gravity = 15.75f; // 9.8 feels like the moon
            m_yVelocity -= gravity * deltaTime;
        }
        displacement.y += m_yVelocity * deltaTime;

        // Move character controller
        const glm::vec3 oldPosition = m_position;
        const glm::vec2 requestedMovement(displacement.x, displacement.z);
        Hell::Physics::MoveCharacterController(m_characterControllerId, displacement);
        m_position = Hell::Physics::GetCharacterControllerPosition(m_characterControllerId);

        const float requestedSquared = glm::dot(requestedMovement, requestedMovement);
        if (requestedSquared > 0.0f) {
            const glm::vec2 actualMovement(m_position.x - oldPosition.x, m_position.z - oldPosition.z);
            const bool madeProgress = glm::dot(actualMovement, requestedMovement) >= requestedSquared * 0.1f;
            m_timeWithoutPathProgress = madeProgress ? 0.0f : m_timeWithoutPathProgress + deltaTime;
        }


        // Check grounded state
        m_grounded = false;
        for (CharacterCollisionReport& report : Hell::Physics::GetCharacterCollisionReports()) {
            m_grounded = (report.characterController == characterController->GetPxController() && report.hitNormal.y > 0.5f);
        }


      // // Check grounded state
      // for (CharacterCollisionReport& report : Hell::Physics::GetCharacterCollisionReports()) {
      //     m_grounded = (report.characterController == characterController->GetPxController() && report.hitNormal.y > 0.5f);
      // }

        Hell::Physics::ClearCharacterControllerCollsionReports();
    }
}
