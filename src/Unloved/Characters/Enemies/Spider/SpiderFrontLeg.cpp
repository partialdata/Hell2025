#include "SpiderFrontLeg.h"

#include "Hell/Math/GLM.h"
#include "Hell/Physics/Physics.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"
#include "Unloved/World/World.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Unloved {
namespace {
    constexpr char LEG_MESH[] = "SpiderFrontLegR";
    constexpr float DEBRIS_LIFETIME = 15.0f;

    Hell::Transform LegPose(SkinnedGameObject& spider) {
        const glm::vec3 knee = spider.GetNodeWorldPosition("Leg04_02.R");
        const glm::vec3 ankle = spider.GetNodeWorldPosition("Leg04_04.R");
        const glm::vec3 axis = glm::normalize(ankle - knee);
        Hell::Transform pose;
        pose.position = glm::mix(knee, ankle, 0.57f);
        const glm::vec3 up = std::abs(axis.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        pose.rotation = glm::eulerAngles(glm::quatLookAtLH(axis, up));
        return pose;
    }
}

void SpiderFrontLeg::SyncHitbox(SkinnedGameObject& spider, uint64_t ownerId, float scale) {
    if (m_hitboxId && scale != m_colliderScale) DisableHitbox();
    if (IsSevered() || scale <= 0.0f) return;
    if (!m_hitboxId && std::ranges::none_of(spider.GetAnimatedMeshNodes().GetNodes(), [](const auto& node) {
        return node.meshName == LEG_MESH;
    })) return;

    const auto pose = LegPose(spider);
    if (m_hitboxId) {
        Hell::Physics::SetRigidDynamicGlobalPose(m_hitboxId, pose.to_mat4());
        return;
    }

    const PhysicsFilterData filter{ .raycastGroup = RAYCAST_ENABLED, .collidesWith = NO_COLLISION };
    m_hitboxId = Hell::Physics::CreateRigidDynamicFromBoxExtents(pose, glm::vec3(0.16f, 0.16f, 0.66f) * scale,
        true, 1.0f, filter, glm::mat4(1.0f));
    m_colliderScale = scale;
    if (auto* body = Hell::Physics::GetRigidDynamicById(m_hitboxId)) {
        for (auto* shape : body->GetPxShapes()) shape->setFlag(PxShapeFlag::eSIMULATION_SHAPE, false);
        Hell::Physics::SetRigidDynamicUserData(m_hitboxId, { m_hitboxId, ownerId, PhysicsType::RIGID_DYNAMIC });
    }
}

void SpiderFrontLeg::DisableHitbox() {
    if (!m_hitboxId) return;
    if (auto* body = Hell::Physics::GetRigidDynamicById(m_hitboxId)) {
        for (auto* shape : body->GetPxShapes()) shape->setFlag(PxShapeFlag::eSCENE_QUERY_SHAPE, false);
    }
    Hell::Physics::MarkRigidDynamicForRemoval(m_hitboxId);
    m_hitboxId = 0;
}

bool SpiderFrontLeg::TakeDamage(uint32_t damage, SkinnedGameObject& spider, const glm::vec3& direction) {
    if (damage < m_health) {
        m_health -= damage;
        return false;
    }

    const auto pose = LegPose(spider);
    const glm::mat4 modelMatrix = spider.GetModelMatrix();
    auto skinning = spider.GetBoneSkinningMatrices();
    const float scale = spider.GetScale().x;
    const uint64_t spiderId = spider.GetObjectId();

    m_debrisObjectId = World::CreateSkinnedGameObject();
    auto* debris = World::GetSkinnedGameObjectByObjectId(m_debrisObjectId);
    if (!debris || !debris->SetSkinnedModel("GiantCaveSpider")) {
        RemoveDebris();
        return false;
    }
    const PhysicsFilterData filter{ .collisionGroup = GENERIC_BOUNCEABLE, .collidesWith = ENVIROMENT_OBSTACLE };
    m_debrisPhysicsId = Hell::Physics::CreateRigidDynamicFromBoxExtents(pose, glm::vec3(0.12f, 0.12f, 0.55f) * scale,
        0.23f, filter, direction * 0.55f + glm::vec3(0, 0.42f, 0));
    if (!m_debrisPhysicsId) {
        RemoveDebris();
        return false;
    }
    if (auto* body = Hell::Physics::GetRigidDynamicById(m_debrisPhysicsId)) {
        body->GetPxRigidDynamic()->setAngularVelocity(PxVec3(4.0f, 1.5f, -6.0f));
    }
    m_debrisModelOffset = glm::inverse(pose.to_mat4()) * modelMatrix;
    m_debrisAge = 0.0f;
    debris->SetAllMeshBlendingModes(BlendingMode::DO_NOT_RENDER);
    debris->SetBlendingModeByMeshName(LEG_MESH, BlendingMode::DEFAULT);
    debris->SetAnimationModeToBindPose();
    debris->SetBindPoseSkinningMatrices(std::move(skinning));
    debris->SetModelMatrixOverride(modelMatrix);
    debris->EnableRendering();

    // Creating debris can relocate skinned objects in the world slot map.
    if (auto* current = World::GetSkinnedGameObjectByObjectId(spiderId)) {
        current->SetBlendingModeByMeshName(LEG_MESH, BlendingMode::DO_NOT_RENDER);
    }
    m_health = 0;
    DisableHitbox();
    return true;
}

void SpiderFrontLeg::UpdateDebris(float deltaTime) {
    if (!m_debrisObjectId) return;
    m_debrisAge += deltaTime;
    auto* debris = World::GetSkinnedGameObjectByObjectId(m_debrisObjectId);
    if (!debris || m_debrisAge >= DEBRIS_LIFETIME) {
        RemoveDebris();
        return;
    }
    debris->SetModelMatrixOverride(Hell::Physics::GetRigidDynamicWorldMatrix(m_debrisPhysicsId) * m_debrisModelOffset);
}

void SpiderFrontLeg::RemoveDebris() {
    if (m_debrisPhysicsId) Hell::Physics::MarkRigidDynamicForRemoval(m_debrisPhysicsId);
    if (m_debrisObjectId) World::RemoveObjectById(m_debrisObjectId);
    m_debrisPhysicsId = 0;
    m_debrisObjectId = 0;
}

void SpiderFrontLeg::CleanUp() {
    DisableHitbox();
    RemoveDebris();
}
}
