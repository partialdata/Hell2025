#include "GenericAnimatedObject.h"

#include <cmath>

namespace Unloved {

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
    m_spider.CleanUp();
}

void GenericAnimatedObject::Update(float deltaTime) {
    m_spider.Update(m_createInfo, deltaTime);
}

void GenericAnimatedObject::SetPosition(const glm::vec3& position) {
    m_createInfo.position = position;
    m_animatedHumanoid.SetPosition(position);
    m_spider.ResetTransform(m_createInfo);
}

void GenericAnimatedObject::SetRotation(const glm::vec3& rotation) {
    m_createInfo.rotation = rotation;
    m_animatedHumanoid.SetRotation(rotation);
    m_spider.ResetTransform(m_createInfo);
}

void GenericAnimatedObject::SetScale(float scale) {
    m_createInfo.scale = scale;
    m_animatedHumanoid.SetScale(scale);
    m_spider.ResetTransform(m_createInfo);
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
        m_spider.Init(m_objectId, m_createInfo);
        return;
    }
    if (m_createInfo.type != GenericAnimatedObjectType::RAT_KING) return;

    if (m_animatedHumanoid.Init(m_objectId, Bible::SkinnedModelPreset::RAT_KING, m_createInfo.position, m_createInfo.rotation, m_createInfo.scale)) {
        m_animatedHumanoid.CreateRagdoll("RatKing");
        m_animatedHumanoid.SetWeapon(Bible::Weapon::GLOCK);
    }
}

}
