#include "GenericAnimatedObject.h"

#include "Hell/Logging.h"
#include "Hell/Math/GLM.h"
#include "Hell/Math/Rotation.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"
#include "Unloved/Systems/Animator/Animator.h"
#include "Unloved/Systems/HeightMap/HeightMap.h"
#include "Unloved/World/World.h"

#include <algorithm>
#include <cmath>

namespace Unloved {

namespace {
    constexpr float SPIDER_WALK_PLAYBACK_RATE = 1.6f;
    constexpr float SPIDER_STRIDE_METERS = 0.19f;
    constexpr float SPIDER_STANCE_SECONDS = 1.2f * 0.60f;
    constexpr float SPIDER_TURN_RATE = 2.5f;
    constexpr float SPIDER_GROUND_CLEARANCE = 0.025f;
}

GenericAnimatedObject::GenericAnimatedObject(uint64_t id, const GenericAnimatedObjectCreateInfo& createInfo, const SpawnOffset& spawnOffset) {
    m_objectId = id;
    m_createInfo = createInfo;
    m_createInfo.position += spawnOffset.translation;
    m_createInfo.rotation.y += spawnOffset.yRotation;
    const float sinYaw = std::sin(spawnOffset.yRotation);
    const float cosYaw = std::cos(spawnOffset.yRotation);
    for (glm::vec2& offset : m_createInfo.patrolOffsets) {
        offset = { cosYaw * offset.x + sinYaw * offset.y, -sinYaw * offset.x + cosYaw * offset.y };
    }
    CreateAnimation();
}

void GenericAnimatedObject::DebugDraw() {
    m_animatedHumanoid.DebugDraw();
}

void GenericAnimatedObject::CleanUp() {
    m_animatedHumanoid.CleanUp();
    if (m_spiderObjectId) World::RemoveObjectById(m_spiderObjectId);
    if (m_spiderAnimatorId) Animator::RemoveAnimatorInstance(m_spiderAnimatorId);
    m_spiderObjectId = 0;
    m_spiderAnimatorId = 0;
}

void GenericAnimatedObject::UpdatePatrol(float deltaTime) {
    const auto& route = m_createInfo.patrolOffsets;
    if (!m_spiderObjectId || route.size() < 2 || deltaTime <= 0.0f || m_createInfo.scale <= 0.0f) return;

    auto* object = World::GetSkinnedGameObjectByObjectId(m_spiderObjectId);
    if (!object) return;

    glm::vec3 position = object->GetPosition();
    const glm::vec2 target = glm::vec2(m_createInfo.position.x, m_createInfo.position.z) + route[m_patrolIndex];
    const glm::vec2 displacement = target - glm::vec2(position.x, position.z);
    const float distance = glm::length(displacement);
    if (distance <= 0.001f) {
        m_patrolIndex = (m_patrolIndex + 1) % route.size();
        return;
    }

    const glm::vec2 direction = displacement / distance;
    const float walkSpeed = SPIDER_STRIDE_METERS / SPIDER_STANCE_SECONDS * SPIDER_WALK_PLAYBACK_RATE * m_createInfo.scale;
    const glm::vec2 step = direction * std::min(distance, walkSpeed * deltaTime);
    position.x += step.x;
    position.z += step.y;
    const auto ground = HeightMap::SampleSurfaceHeight(position.x, position.z);
    if (!ground) return;

    const float yawDelta = Hell::Math::WrapRadians(std::atan2(direction.x, direction.y) - m_patrolYaw);
    const float maxTurn = SPIDER_TURN_RATE * deltaTime;
    m_patrolYaw = Hell::Math::WrapRadians(m_patrolYaw + std::clamp(yawDelta, -maxTurn, maxTurn));
    position.y = *ground + SPIDER_GROUND_CLEARANCE;
    object->SetPosition(position);
    object->SetRotationY(m_patrolYaw);
}

void GenericAnimatedObject::SetPosition(const glm::vec3& position) {
    m_createInfo.position = position;
    m_animatedHumanoid.SetPosition(position);
    UpdateSpiderTransform();
}

void GenericAnimatedObject::SetRotation(const glm::vec3& rotation) {
    m_createInfo.rotation = rotation;
    m_animatedHumanoid.SetRotation(rotation);
    UpdateSpiderTransform();
}

void GenericAnimatedObject::SetScale(float scale) {
    m_createInfo.scale = scale;
    m_animatedHumanoid.SetScale(scale);
    UpdateSpiderTransform();
}

void GenericAnimatedObject::SetType(GenericAnimatedObjectType type) {
    if (m_createInfo.type == type) return;

    CleanUp();
    m_createInfo.type = type;
    CreateAnimation();
}

void GenericAnimatedObject::SetCrouchBlend(float crouchBlend) {
    m_animatedHumanoid.SetCrouchBlend(crouchBlend);
}

void GenericAnimatedObject::SetMovementBlend(float movementBlend) {
    m_animatedHumanoid.SetMovementBlend(movementBlend);
}

void GenericAnimatedObject::SetWeaponAnimation(Bible::AnimationSlot animationSlot) {
    m_animatedHumanoid.SetWeaponAnimation(animationSlot);
}

void GenericAnimatedObject::SetDebugDraw(bool debugDraw) {
    m_animatedHumanoid.SetDebugDraw(debugDraw);
}

void GenericAnimatedObject::SetDebugDrawEjectionPort(bool debugDrawEjectionPort) {
    m_animatedHumanoid.SetDebugDrawEjectionPort(debugDrawEjectionPort);
}

void GenericAnimatedObject::CreateAnimation() {
    if (m_createInfo.type == GenericAnimatedObjectType::CAVE_SPIDER) {
        CreateSpiderAnimation();
        return;
    }
    if (m_createInfo.type != GenericAnimatedObjectType::RAT_KING) return;

    if (m_animatedHumanoid.Init(m_objectId, Bible::SkinnedModelPreset::RAT_KING, m_createInfo.position, m_createInfo.rotation, m_createInfo.scale)) {
        m_animatedHumanoid.CreateRagdoll("RatKing");
        m_animatedHumanoid.SetWeapon(Bible::Weapon::GLOCK);
    }
}

void GenericAnimatedObject::CreateSpiderAnimation() {
    constexpr const char* modelName = "GiantCaveSpider";
    constexpr const char* walkAnimation = "GiantCaveSpider/walk";
    if (!Hell::ResourceManager::GetAnimationPtr(walkAnimation)) return;

    m_spiderObjectId = World::CreateSkinnedGameObject();
    auto* object = World::GetSkinnedGameObjectByObjectId(m_spiderObjectId);
    if (!object || !object->SetSkinnedModel(modelName)) {
        CleanUp();
        return;
    }

    m_spiderAnimatorId = Animator::CreateAnimatorInstance();
    auto* animator = Animator::GetAnimatorInstanceByObjectId(m_spiderAnimatorId);
    if (!animator) {
        CleanUp();
        return;
    }

    animator->RegisterSkinnedModels({ modelName });
    const float playbackRate = m_createInfo.patrolOffsets.size() >= 2 ? SPIDER_WALK_PLAYBACK_RATE : 1.0f;
    animator->PlayAndLoopAnimation(animator->CreateAnimationLayer(), walkAnimation, playbackRate);
    animator->Update(0.0f);
    object->SetOwnerObjectId(m_objectId);
    object->SetAnimatorInstanceId(m_spiderAnimatorId);
    object->SetAnimationModeToAnimated();
    UpdateSpiderTransform();
    object->EnableRendering();
    Logging::Debug() << "Placed giant cave spider at " << m_createInfo.position << "\n";
}

void GenericAnimatedObject::UpdateSpiderTransform() {
    auto* object = m_spiderObjectId ? World::GetSkinnedGameObjectByObjectId(m_spiderObjectId) : nullptr;
    if (!object) return;
    m_patrolIndex = 0;
    m_patrolYaw = m_createInfo.rotation.y;
    object->SetPosition(m_createInfo.position);
    object->SetRotationX(m_createInfo.rotation.x);
    object->SetRotationY(m_createInfo.rotation.y);
    object->SetRotationZ(m_createInfo.rotation.z);
    object->SetScale(m_createInfo.scale);
}

}
