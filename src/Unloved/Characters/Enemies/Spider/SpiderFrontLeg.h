#pragma once

#include <cstdint>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace Unloved {
struct SkinnedGameObject;

class SpiderFrontLeg {
public:
    void SyncHitbox(SkinnedGameObject& spider, uint64_t ownerId, float scale);
    void DisableHitbox();
    bool IsHit(uint64_t physicsId) const { return m_hitboxId && m_hitboxId == physicsId; }
    bool TakeDamage(uint32_t damage, SkinnedGameObject& spider, const glm::vec3& direction);
    bool IsSevered() const { return m_health == 0; }
    void UpdateDebris(float deltaTime);
    void CleanUp();

private:
    void RemoveDebris();

    uint64_t m_hitboxId = 0;
    uint64_t m_debrisPhysicsId = 0;
    uint64_t m_debrisObjectId = 0;
    uint32_t m_health = 30;
    float m_colliderScale = 0.0f;
    float m_debrisAge = 0.0f;
    glm::mat4 m_debrisModelOffset{1.0f};
};
}
