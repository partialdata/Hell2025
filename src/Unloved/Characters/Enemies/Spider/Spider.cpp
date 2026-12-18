#include "Spider.h"

#include "Hell/Logging.h"
#include "Hell/Math/GLM.h"
#include "Hell/Math/Rotation.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Unloved/Common/CreateInfo.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"
#include "Unloved/Session/Session.h"
#include "Unloved/Systems/Animator/Animator.h"
#include "Unloved/Systems/CoarseWorldBVH/CoarseWorldBVH.h"
#include "Unloved/Systems/HeightMap/HeightMap.h"
#include "Unloved/Systems/NavMesh/NavMesh.h"
#include "Unloved/World/World.h"

#include <algorithm>
#include <cmath>

namespace Unloved {
namespace {
    constexpr const char* MODEL = "GiantCaveSpider";
    constexpr const char* WALK = "GiantCaveSpider/walk";
    constexpr const char* LUNGE = "GiantCaveSpider/lunge";
    constexpr float PATROL_RATE = 1.6f;
    constexpr float CHASE_RATE = 4.0f;
    constexpr float WALK_SPEED = 0.19f / (1.2f * 0.60f);
    constexpr float CLEARANCE = 0.025f;
    constexpr float BODY_RADIUS = 0.28f;
    constexpr float TURN_RATE = 5.0f;
    constexpr float DETECT_RADIUS = 6.0f;
    constexpr float LOSE_RADIUS = 9.0f;
    constexpr float ATTACK_RADIUS = 2.3f;
    constexpr float MAX_LEVEL_DIFFERENCE = 1.1f;
    constexpr float RECOVERY_SECONDS = 0.75f;
    constexpr int LUNGE_DAMAGE = 25;

    // Baked markers are takeoff, strike and landing at frames 10, 18 and 23.
    // The clip starts at frame 1 and ends at frame 34.
    constexpr float TAKEOFF = 9.0f / 33.0f;
    constexpr float STRIKE = 17.0f / 33.0f;
    constexpr float LAND = 22.0f / 33.0f;

    glm::vec2 XZ(glm::vec3 p) { return { p.x, p.z }; }

    glm::vec3 GroundPosition(glm::vec2 p, float fallbackHeight) {
        return { p.x, HeightMap::SampleSurfaceHeight(p.x, p.y).value_or(fallbackHeight - CLEARANCE) + CLEARANCE, p.y };
    }

    bool CanSee(glm::vec3 from, glm::vec3 feet) {
        return !CoarseWorldBVH::AnyHitWithDoors(from + glm::vec3(0.0f, 0.5f, 0.0f),
            feet + glm::vec3(0.0f, 0.8f, 0.0f));
    }

    bool CanCross(glm::vec3 from, glm::vec3 to, float scale) {
        const glm::vec2 difference = XZ(to - from);
        const float distance = glm::length(difference);
        if (distance < 0.001f) return true;
        const glm::vec2 direction = difference / distance;
        const float radius = BODY_RADIUS * scale;
        const glm::vec3 side(-direction.y * radius, 0.0f, direction.x * radius);
        const glm::vec3 lift(0.0f, 0.32f * scale, 0.0f);
        return !CoarseWorldBVH::AnyHitWithDoors(from + lift, to + lift) &&
               !CoarseWorldBVH::AnyHitWithDoors(from + lift + side, to + lift + side) &&
               !CoarseWorldBVH::AnyHitWithDoors(from + lift - side, to + lift - side);
    }

    Player* FindTarget(glm::vec3 position, uint64_t currentId) {
        if (Session::GetGameMode() != GameMode::CAMPAIGN) return nullptr;
        if (auto* target = Session::GetPlayerById(currentId);
            target && target->IsAlive() && glm::distance(position, target->GetFootPosition()) <= LOSE_RADIUS) {
            return target;
        }

        Player* nearest = nullptr;
        float nearestDistance = DETECT_RADIUS;
        for (uint64_t id : Session::GetLocalPlayerIds()) {
            auto* player = Session::GetPlayerById(id);
            if (!player || !player->IsAlive()) continue;
            const glm::vec3 feet = player->GetFootPosition();
            const float range = glm::distance(position, feet);
            if (range < nearestDistance && std::abs(position.y - feet.y) <= MAX_LEVEL_DIFFERENCE && CanSee(position, feet)) {
                nearest = player;
                nearestDistance = range;
            }
        }
        return nearest;
    }
}

void Spider::Init(uint64_t ownerId, const GenericAnimatedObjectCreateInfo& info) {
    if (!Hell::ResourceManager::GetAnimationPtr(WALK)) return;
    m_ownerId = ownerId;
    m_objectId = World::CreateSkinnedGameObject();
    auto* object = World::GetSkinnedGameObjectByObjectId(m_objectId);
    if (!object || !object->SetSkinnedModel(MODEL)) {
        CleanUp();
        return;
    }

    m_animatorId = Animator::CreateAnimatorInstance();
    auto* animator = Animator::GetAnimatorInstanceByObjectId(m_animatorId);
    if (!animator) {
        CleanUp();
        return;
    }
    m_hasLunge = Hell::ResourceManager::GetAnimationPtr(LUNGE) != nullptr;
    animator->RegisterSkinnedModels({ MODEL });
    m_layer = animator->CreateAnimationLayer();
    object->SetAnimatorInstanceId(m_animatorId);
    object->SetOwnerObjectId(ownerId);
    object->SetAnimationModeToAnimated();
    ResetTransform(info);
    animator->Update(0.0f);
    object->EnableRendering();
    Logging::Debug() << "Placed giant cave spider at " << info.position << "\n";
}

void Spider::CleanUp() {
    if (m_objectId) World::RemoveObjectById(m_objectId);
    if (m_animatorId) Animator::RemoveAnimatorInstance(m_animatorId);
    *this = Spider{};
}

void Spider::ResetTransform(const GenericAnimatedObjectCreateInfo& info) {
    if (!m_objectId) return;
    auto* object = World::GetSkinnedGameObjectByObjectId(m_objectId);
    if (!object) return;

    m_state = State::Patrol;
    m_targetId = 0;
    m_patrolIndex = 0;
    m_path.clear();
    m_pathRefresh = 0.0f;
    m_yaw = info.rotation.y;
    object->SetPosition(info.position);
    object->SetRotationX(info.rotation.x);
    object->SetRotationY(m_yaw);
    object->SetRotationZ(info.rotation.z);
    object->SetScale(info.scale);
    if (auto* animator = Animator::GetAnimatorInstanceByObjectId(m_animatorId)) {
        SetWalkRate(*animator, info.patrolOffsets.size() >= 2 ? PATROL_RATE : 0.0f);
    }
}

void Spider::Update(const GenericAnimatedObjectCreateInfo& info, float deltaTime) {
    if (!m_objectId || deltaTime <= 0.0f || info.scale <= 0.0f) return;
    auto* object = World::GetSkinnedGameObjectByObjectId(m_objectId);
    auto* animator = Animator::GetAnimatorInstanceByObjectId(m_animatorId);
    if (!object || !animator) return;

    if (m_state == State::Lunge) {
        UpdateLunge(*object, *animator, info.scale, deltaTime);
        return;
    }

    const glm::vec3 position = object->GetPosition();
    Player* target = m_hasLunge ? FindTarget(position, m_targetId) : nullptr;
    const uint64_t targetId = target ? target->GetPlayerId() : 0;
    if (targetId != m_targetId) {
        m_targetId = targetId;
        m_path.clear();
        m_pathRefresh = 0.0f;
    }
    m_state = target ? State::Chase : State::Patrol;

    glm::vec3 destination;
    if (target) {
        const glm::vec3 feet = target->GetFootPosition();
        const glm::vec2 toTarget = XZ(feet - position);
        const float distance = glm::length(toTarget);
        if (distance <= ATTACK_RADIUS && std::abs(feet.y - position.y) <= MAX_LEVEL_DIFFERENCE && CanSee(position, feet)) {
            const glm::vec2 direction = distance > 0.001f ? toTarget / distance : glm::vec2(std::sin(m_yaw), std::cos(m_yaw));
            Face(direction, *object, deltaTime);
            if (glm::dot(direction, glm::vec2(std::sin(m_yaw), std::cos(m_yaw))) >= 0.95f) {
                StartLunge(*animator, direction, distance);
            } else {
                SetWalkRate(*animator, 0.0f);
            }
            return;
        }
        destination = GroundPosition(XZ(feet), position.y);
    } else {
        const auto& route = info.patrolOffsets;
        if (route.size() < 2) {
            SetWalkRate(*animator, 0.0f);
            return;
        }
        destination = GroundPosition(XZ(info.position) + route[m_patrolIndex], position.y);
        if (glm::length(XZ(destination - position)) <= 0.001f) {
            m_patrolIndex = (m_patrolIndex + 1) % route.size();
            destination = GroundPosition(XZ(info.position) + route[m_patrolIndex], position.y);
            m_pathRefresh = 0.0f;
        }
    }

    const auto waypoint = FindStep(position, destination, info.scale, deltaTime);
    if (!waypoint) {
        SetWalkRate(*animator, 0.0f);
        return;
    }
    const glm::vec2 displacement = XZ(*waypoint - position);
    const float distance = glm::length(displacement);
    if (distance <= 0.001f) {
        SetWalkRate(*animator, 0.0f);
        return;
    }

    const glm::vec2 direction = displacement / distance;
    const float rate = m_state == State::Chase ? CHASE_RATE : PATROL_RATE;
    Face(direction, *object, deltaTime);
    const float step = std::min(distance, WALK_SPEED * rate * info.scale * deltaTime);
    SetWalkRate(*animator, Move(*object, direction * step, info.scale) ? rate : 0.0f);
}

void Spider::StartLunge(AnimatorInstance& animator, glm::vec2 direction, float distance) {
    m_state = State::Lunge;
    m_walkRate = -1.0f;
    m_lungeDirection = direction;
    m_lungeTravel = std::clamp(distance - 0.55f, 0.0f, 1.75f);
    m_lungeProgress = 0.0f;
    m_recovery = RECOVERY_SECONDS;
    m_strikeResolved = false;
    animator.PlayAnimation(m_layer, LUNGE, 1.0f);
}

void Spider::UpdateLunge(SkinnedGameObject& object, AnimatorInstance& animator, float scale, float deltaTime) {
    const float phase = animator.GetAnimationPhase(m_layer);
    const auto travelAt = [](float pose) {
        const float t = std::clamp((pose - TAKEOFF) / (LAND - TAKEOFF), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    const auto advance = [&](float pose) {
        const float progress = travelAt(pose);
        const float step = (progress - m_lungeProgress) * m_lungeTravel;
        if (step > 0.0f) Move(object, m_lungeDirection * step, scale);
        m_lungeProgress = progress;
    };

    if (!m_strikeResolved && phase >= STRIKE) {
        // If a frame crossed contact, evaluate the hit before the rest of its travel.
        advance(STRIKE);
        m_strikeResolved = true;
        if (auto* player = Session::GetPlayerById(m_targetId); player && player->IsAlive()) {
            const glm::vec3 position = object.GetPosition();
            const glm::vec3 feet = player->GetFootPosition();
            const glm::vec2 reach = XZ(position) + m_lungeDirection * (0.55f * scale);
            if (glm::distance(reach, XZ(feet)) <= 0.78f * scale &&
                std::abs(feet.y - position.y) <= MAX_LEVEL_DIFFERENCE && CanSee(position, feet)) {
                player->GiveDamage(LUNGE_DAMAGE, m_ownerId);
            }
        }
    }
    advance(phase);

    if (animator.IsAnimationComplete(m_layer)) {
        m_recovery -= deltaTime;
        if (m_recovery <= 0.0f) m_state = State::Chase;
    }
}

void Spider::Face(glm::vec2 direction, SkinnedGameObject& object, float deltaTime) {
    const float delta = Hell::Math::WrapRadians(std::atan2(direction.x, direction.y) - m_yaw);
    const float limit = TURN_RATE * deltaTime;
    m_yaw = Hell::Math::WrapRadians(m_yaw + std::clamp(delta, -limit, limit));
    object.SetRotationY(m_yaw);
}

void Spider::SetWalkRate(AnimatorInstance& animator, float rate) {
    if (rate == m_walkRate) return;
    animator.PlayAndLoopAnimation(m_layer, WALK, rate);
    m_walkRate = rate;
}

bool Spider::Move(SkinnedGameObject& object, glm::vec2 displacement, float scale) {
    const glm::vec3 position = object.GetPosition();
    const glm::vec2 next = XZ(position) + displacement;
    const auto ground = HeightMap::SampleSurfaceHeight(next.x, next.y);
    if (!ground) return false;
    const glm::vec3 target(next.x, *ground + CLEARANCE, next.y);
    if (!CanCross(position, target, scale)) return false;
    object.SetPosition(target);
    return true;
}

std::optional<glm::vec3> Spider::FindStep(glm::vec3 position, glm::vec3 destination, float scale, float deltaTime) {
    if (CanCross(position, destination, scale)) {
        m_path.clear();
        m_pathRefresh = 0.0f;
        return destination;
    }

    m_pathRefresh -= deltaTime;
    if (m_pathRefresh <= 0.0f) {
        m_path = NavMeshManager::FindPath(position, destination);
        m_pathIndex = 1;
        m_pathRefresh = 0.25f;
    }
    while (m_pathIndex < m_path.size() && glm::distance(XZ(position), XZ(m_path[m_pathIndex])) < 0.12f) ++m_pathIndex;
    if (m_pathIndex >= m_path.size()) return std::nullopt;
    return m_path[m_pathIndex];
}

}
