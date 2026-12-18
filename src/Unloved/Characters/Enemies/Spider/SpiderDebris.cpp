#include "SpiderDebris.h"

#include "Hell/Math/GLM.h"
#include "Hell/Physics/Physics.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"
#include "Unloved/World/World.h"

#include <algorithm>
#include <utility>

namespace Unloved {

bool SpiderDebris::Detach(SkinnedGameObject& spider, const std::string& meshName, const Hell::Transform& pose,
                         glm::vec3 extents, float mass, glm::vec3 impulse, glm::vec3 spin) {
    if (m_objectId || std::ranges::none_of(spider.GetAnimatedMeshNodes().GetNodes(), [&](const auto& node) {
        return node.meshName == meshName && node.blendingMode != BlendingMode::DO_NOT_RENDER;
    })) return false;

    const glm::mat4 modelMatrix = spider.GetModelMatrix();
    auto skinning = spider.GetBoneSkinningMatrices();
    const uint64_t spiderId = spider.GetObjectId();
    m_objectId = World::CreateSkinnedGameObject();
    auto* debris = World::GetSkinnedGameObjectByObjectId(m_objectId);
    if (!debris || !debris->SetSkinnedModel("GiantCaveSpider")) {
        CleanUp();
        return false;
    }
    const PhysicsFilterData filter{ .collisionGroup = GENERIC_BOUNCEABLE, .collidesWith = ENVIROMENT_OBSTACLE };
    m_physicsId = Hell::Physics::CreateRigidDynamicFromBoxExtents(pose, extents, mass, filter, impulse);
    if (!m_physicsId) {
        CleanUp();
        return false;
    }
    if (auto* body = Hell::Physics::GetRigidDynamicById(m_physicsId)) {
        body->GetPxRigidDynamic()->setAngularVelocity(Hell::Physics::GlmVec3toPxVec3(spin));
    }
    m_modelOffset = glm::inverse(pose.to_mat4()) * modelMatrix;
    m_age = 0.0f;
    debris->SetAllMeshBlendingModes(BlendingMode::DO_NOT_RENDER);
    debris->SetBlendingModeByMeshName(meshName, BlendingMode::DEFAULT);
    debris->SetAnimationModeToBindPose();
    debris->SetBindPoseSkinningMatrices(std::move(skinning));
    debris->SetModelMatrixOverride(modelMatrix);
    debris->EnableRendering();

    // Creating debris can relocate the source in the world slot map.
    if (auto* current = World::GetSkinnedGameObjectByObjectId(spiderId)) {
        current->SetBlendingModeByMeshName(meshName, BlendingMode::DO_NOT_RENDER);
    }
    return true;
}

void SpiderDebris::Update(float deltaTime) {
    if (!m_objectId) return;
    m_age += deltaTime;
    auto* debris = World::GetSkinnedGameObjectByObjectId(m_objectId);
    if (!debris || m_age >= 15.0f) {
        CleanUp();
        return;
    }
    debris->SetModelMatrixOverride(Hell::Physics::GetRigidDynamicWorldMatrix(m_physicsId) * m_modelOffset);
}

void SpiderDebris::CleanUp() {
    if (m_physicsId) Hell::Physics::MarkRigidDynamicForRemoval(m_physicsId);
    if (m_objectId) World::RemoveObjectById(m_objectId);
    m_physicsId = 0;
    m_objectId = 0;
}
}
