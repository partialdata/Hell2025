#pragma once

#include "SpiderLeg.h"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <array>
#include <optional>
#include <vector>

struct GenericAnimatedObjectCreateInfo;

namespace Unloved {

struct AnimatorInstance;
struct Player;
struct SkinnedGameObject;

enum class SpiderHitResult { Ignored, Hit, LegSevered, Killed };

class Spider {
public:
    void Init(uint64_t ownerId, const GenericAnimatedObjectCreateInfo& info);
    void CleanUp();
    void ResetTransform(const GenericAnimatedObjectCreateInfo& info);
    void Update(const GenericAnimatedObjectCreateInfo& info, float deltaTime);
    SpiderHitResult TakeHit(uint32_t damage, uint64_t attackerId, uint64_t physicsId, const glm::vec3& direction);

private:
    enum class State { Patrol, Chase, Lunge, Dead };

    void UpdateBehavior(const GenericAnimatedObjectCreateInfo& info, SkinnedGameObject& object, AnimatorInstance& animator, float deltaTime);
    void PlayDeathLanding(SkinnedGameObject& object);
    void SyncBodyCollider(SkinnedGameObject& object, float scale);
    void RemoveBodyCollider();
    glm::mat4 GetBodyPose(SkinnedGameObject& object) const;
    void UpdateLunge(SkinnedGameObject& object, AnimatorInstance& animator, float scale, float deltaTime);
    void StartLunge(AnimatorInstance& animator, glm::vec2 direction, float travel);
    bool Face(glm::vec2 direction, SkinnedGameObject& object, float deltaTime);
    void WaitAfterBlockedMove(Player* target, SkinnedGameObject& object, AnimatorInstance& animator, float deltaTime);
    void SetWalkRate(AnimatorInstance& animator, float rate);
    bool Move(SkinnedGameObject& object, glm::vec2 displacement, float scale);
    std::optional<glm::vec3> FindStep(glm::vec3 position, glm::vec3 destination, float scale, float deltaTime);

    uint64_t m_ownerId = 0;
    uint64_t m_objectId = 0;
    uint64_t m_animatorId = 0;
    uint64_t m_bodyColliderId = 0;
    uint64_t m_targetId = 0;
    uint64_t m_blockedTargetId = 0;
    uint32_t m_layer = 0;
    uint32_t m_deathLayer = UINT32_MAX;
    uint32_t m_health = 75;
    State m_state = State::Patrol;
    size_t m_patrolIndex = 0;
    size_t m_pathIndex = 0;
    std::vector<glm::vec3> m_path;
    std::array<SpiderLeg, 8> m_legs{{
        {1, SpiderLeg::Side::Left}, {2, SpiderLeg::Side::Left},
        {3, SpiderLeg::Side::Left}, {4, SpiderLeg::Side::Left},
        {1, SpiderLeg::Side::Right}, {2, SpiderLeg::Side::Right},
        {3, SpiderLeg::Side::Right}, {4, SpiderLeg::Side::Right},
    }};
    size_t m_legsLost = 0;
    std::array<SpiderDebris, 2> m_abdomenDebris;
    float m_pathRefresh = 0.0f;
    float m_yaw = 0.0f;
    float m_walkRate = -1.0f;
    float m_colliderScale = 0.0f;
    float m_blockedSeconds = 0.0f;
    float m_retreatRemaining = 0.0f;
    glm::vec2 m_lastMoveDirection{0.0f, 1.0f};
    glm::vec2 m_retreatDirection{0.0f, -1.0f};
    glm::vec3 m_blockedTargetPosition{0.0f};
    float m_deathBlend = 0.0f;
    float m_staggerRemaining = 0.0f;
    glm::vec2 m_lungeDirection{0.0f, 1.0f};
    float m_lungeTravel = 0.0f;
    float m_lungeProgress = 0.0f;
    float m_recovery = 0.0f;
    bool m_strikeResolved = false;
    bool m_deathSplashPlayed = false;
    bool m_ruptureOnLanding = false;
    bool m_hasLunge = false;
};

}
