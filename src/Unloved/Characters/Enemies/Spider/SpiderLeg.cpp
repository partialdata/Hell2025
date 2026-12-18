#include "SpiderLeg.h"

#include "Hell/Math/GLM.h"
#include "Hell/Physics/Physics.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"


#include <algorithm>
#include <cmath>


namespace Unloved {
namespace {
    Hell::Transform LegPose(const glm::vec3& knee, const glm::vec3& ankle) {
        const glm::vec3 axis = glm::normalize(ankle - knee);
        Hell::Transform pose;
        pose.position = glm::mix(knee, ankle, 0.57f);
        const glm::vec3 up = std::abs(axis.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        pose.rotation = glm::eulerAngles(glm::quatLookAtLH(axis, up));
        return pose;
    }
}

SpiderLeg::SpiderLeg(int number, Side side) {
    const std::string leg = "Leg0" + std::to_string(number);
    const char suffix = side == Side::Left ? 'L' : 'R';
    m_meshName = "Spider" + leg + suffix;
    m_kneeName = leg + "_02." + suffix;
    m_ankleName = leg + "_04." + suffix;
}

void SpiderLeg::SyncHitbox(SkinnedGameObject& spider, uint64_t ownerId, float scale) {
    if (m_hitboxId && scale != m_colliderScale) DisableHitbox();
    if (IsSevered() || scale <= 0.0f) return;
    if (!m_hitboxId && std::ranges::none_of(spider.GetAnimatedMeshNodes().GetNodes(), [this](const auto& node) {
        return node.meshName == m_meshName;
    })) return;

    const glm::vec3 knee = spider.GetNodeWorldPosition(m_kneeName);
    const glm::vec3 ankle = spider.GetNodeWorldPosition(m_ankleName);
    const auto pose = LegPose(knee, ankle);
    if (m_hitboxId) {
        Hell::Physics::SetRigidDynamicGlobalPose(m_hitboxId, pose.to_mat4());
        return;
    }

    const PhysicsFilterData filter{ .raycastGroup = RAYCAST_ENABLED, .collidesWith = NO_COLLISION };
    const float depth = glm::distance(knee, ankle) + 0.14f * scale;
    m_hitboxId = Hell::Physics::CreateRigidDynamicFromBoxExtents(pose, glm::vec3(0.16f * scale, 0.16f * scale, depth),
        true, 1.0f, filter, glm::mat4(1.0f));
    m_colliderScale = scale;
    if (auto* body = Hell::Physics::GetRigidDynamicById(m_hitboxId)) {
        for (auto* shape : body->GetPxShapes()) shape->setFlag(PxShapeFlag::eSIMULATION_SHAPE, false);
        Hell::Physics::SetRigidDynamicUserData(m_hitboxId, { m_hitboxId, ownerId, PhysicsType::RIGID_DYNAMIC });
    }
}

void SpiderLeg::DisableHitbox() {
    if (!m_hitboxId) return;
    if (auto* body = Hell::Physics::GetRigidDynamicById(m_hitboxId)) {
        for (auto* shape : body->GetPxShapes()) shape->setFlag(PxShapeFlag::eSCENE_QUERY_SHAPE, false);
    }
    Hell::Physics::MarkRigidDynamicForRemoval(m_hitboxId);
    m_hitboxId = 0;
}

bool SpiderLeg::TakeDamage(uint32_t damage, SkinnedGameObject& spider, const glm::vec3& direction) {
    if (damage < m_health) {
        m_health -= damage;
        return false;
    }

    const glm::vec3 knee = spider.GetNodeWorldPosition(m_kneeName);
    const glm::vec3 ankle = spider.GetNodeWorldPosition(m_ankleName);
    const auto pose = LegPose(knee, ankle);
    const float scale = spider.GetScale().x;
    if (!m_debris.Detach(spider, m_meshName, pose, {0.12f * scale, 0.12f * scale, glm::distance(knee, ankle)},
        0.23f, direction * 0.55f + glm::vec3(0, 0.42f, 0), {4, 1.5f, -6})) return false;
    m_health = 0;
    DisableHitbox();
    return true;
}

void SpiderLeg::CleanUp() {
    DisableHitbox();
    m_debris.CleanUp();
}
}
