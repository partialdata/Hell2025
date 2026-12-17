#include "AnimatorInstance.h"

#include "Hell/Math/Rotation.h"

#include <algorithm>
#include <cmath>

namespace Unloved {

    void AnimatorInstance::ApplyTwoBoneReach(const std::string& wristNodeName, const glm::vec3& target) {
        const auto& nodes = m_skeleton.GetNodes();
        const int32_t wrist = m_skeleton.GetNodeIndex(wristNodeName);
        if (wrist < 0 || m_globalPose.size() != nodes.size()) return;
        const int32_t elbow = nodes[wrist].parentIndex;
        if (elbow < 0) return;
        const int32_t shoulder = nodes[elbow].parentIndex;
        if (shoulder < 0) return;
        const int32_t parent = nodes[shoulder].parentIndex;

        const glm::vec3 shoulderPosition = m_globalPose[shoulder][3];
        const glm::vec3 elbowPosition = m_globalPose[elbow][3];
        const glm::vec3 wristPosition = m_globalPose[wrist][3];
        const glm::vec3 upper = elbowPosition - shoulderPosition;
        const glm::vec3 lower = wristPosition - elbowPosition;
        const glm::vec3 reach = target - shoulderPosition;
        const float upperLength = glm::length(upper);
        const float lowerLength = glm::length(lower);
        const float targetDistance = glm::length(reach);
        constexpr float EPSILON = 0.0001f;
        if (upperLength <= EPSILON || lowerLength <= EPSILON || targetDistance <= EPSILON) return;

        const glm::vec3 direction = reach / targetDistance;
        const float distance = std::clamp(targetDistance, std::abs(upperLength - lowerLength) + EPSILON,
                                          upperLength + lowerLength - EPSILON);
        // Keep the elbow on the animated side of the reach axis.
        glm::vec3 bend = upper - direction * glm::dot(upper, direction);
        if (glm::dot(bend, bend) < EPSILON * EPSILON) {
            const glm::vec3 axis = std::abs(direction.y) < 0.9f ? glm::vec3(0, -1, 0) : glm::vec3(1, 0, 0);
            bend = axis - direction * glm::dot(axis, direction);
        }
        const float along = (upperLength * upperLength - lowerLength * lowerLength + distance * distance) / (2.0f * distance);
        const float height = std::sqrt(std::max(0.0f, upperLength * upperLength - along * along));
        const glm::vec3 solvedUpper = direction * along + glm::normalize(bend) * height;
        const glm::vec3 solvedLower = direction * distance - solvedUpper;

        const glm::quat upperDelta = glm::rotation(upper / upperLength, glm::normalize(solvedUpper));
        const glm::quat lowerDelta = glm::rotation(upperDelta * (lower / lowerLength), glm::normalize(solvedLower));
        const glm::quat parentRotation = parent >= 0
            ? Hell::QuatTransform(m_globalPose[parent]).rotation : glm::quat(1, 0, 0, 0);
        const glm::quat shoulderRotation = upperDelta * Hell::QuatTransform(m_globalPose[shoulder]).rotation;
        const glm::quat elbowRotation = lowerDelta * upperDelta * Hell::QuatTransform(m_globalPose[elbow]).rotation;
        const glm::quat wristRotation = Hell::QuatTransform(m_globalPose[wrist]).rotation;

        m_localPose[shoulder].rotation = glm::normalize(glm::inverse(parentRotation) * shoulderRotation);
        m_localPose[elbow].rotation = glm::normalize(glm::inverse(shoulderRotation) * elbowRotation);
        m_localPose[wrist].rotation = glm::normalize(glm::inverse(elbowRotation) * wristRotation);
        CalculateGlobalPose();
        CalculateBoneSkinningMatrices();
        m_poseChangedThisFrame = true;
        m_poseChangePending = true;
    }
}
