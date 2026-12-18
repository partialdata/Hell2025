#include "Spider.h"

#include "Hell/Logging.h"
#include "Hell/Math/GLM.h"
#include "Hell/Math/Rotation.h"
#include "Hell/Physics/Physics.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Unloved/Common/CreateInfo.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"
#include "Unloved/Session/Session.h"
#include "Unloved/Systems/Animator/Animator.h"
#include "Unloved/Systems/Blood/SpiderBlood.h"
#include "Unloved/Systems/GameAudio/GameAudio.h"
#include "Unloved/Systems/CoarseWorldBVH/CoarseWorldBVH.h"
#include "Unloved/Systems/Combat/CombatRewards.h"
#include "Unloved/Systems/HeightMap/HeightMap.h"
#include "Unloved/Systems/NavMesh/NavMesh.h"
#include "Unloved/World/World.h"

#include <algorithm>
#include <cmath>

namespace Unloved {
namespace {
    constexpr const char* MODEL = "GiantCaveSpider";
    constexpr const char* WALK = "GiantCaveSpider/walk";
    constexpr const char* LIMP = "GiantCaveSpider/limp";
    constexpr const char* LUNGE = "GiantCaveSpider/lunge";
    constexpr const char* DEATH = "GiantCaveSpider/death";
    constexpr float PATROL_RATE = 1.6f;
    constexpr float CHASE_RATE = 4.0f;
    constexpr float WALK_SPEED = 0.19f / (1.2f * 0.60f);
    constexpr float CLEARANCE = 0.025f;
    constexpr float BODY_RADIUS = 0.28f;
    constexpr glm::vec3 BODY_COLLIDER_HALF_EXTENTS(0.27f, 0.23f, 0.48f);
    // World clearance includes the legs and airborne pose. The smaller body box
    // remains the target for bullets and player movement.
    constexpr glm::vec3 WALK_CLEARANCE_SIZE(1.62f, 0.72f, 1.74f);
    constexpr glm::vec3 LUNGE_CLEARANCE_SIZE(1.62f, 1.06f, 2.12f);
    // Square containing the walking box at any yaw.
    constexpr glm::vec3 TURN_CLEARANCE_SIZE(2.40f, 0.72f, 2.40f);
    constexpr float TURN_RATE = 5.0f;
    constexpr float DETECT_RADIUS = 6.0f;
    constexpr float LOSE_RADIUS = 9.0f;
    constexpr float ATTACK_RADIUS = 2.3f;
    constexpr float MAX_LEVEL_DIFFERENCE = 1.1f;
    constexpr float RECOVERY_SECONDS = 0.75f;
    constexpr float DEATH_BLEND_SECONDS = 0.10f;
    constexpr float LEG_LOSS_STAGGER = 0.32f;
    constexpr size_t LIMP_THRESHOLD = 2;
    constexpr size_t LUNGE_DISABLED_THRESHOLD = 3;
    constexpr std::array<float, 9> SPEED_BY_LEGS_LOST{1.0f, 0.78f, 0.66f, 0.54f, 0.43f, 0.33f, 0.24f, 0.14f, 0.0f};
    constexpr float BLOCKED_SECONDS = 0.65f;
    constexpr float RETREAT_DISTANCE = 0.70f;
    constexpr float TARGET_MOVE_TO_RETRY = 0.85f;
    constexpr int LUNGE_DAMAGE = 25;

    // Baked markers are takeoff, strike and landing at frames 10, 18 and 23.
    // The clip starts at frame 1 and ends at frame 34.
    constexpr float TAKEOFF = 9.0f / 33.0f;
    constexpr float STRIKE = 17.0f / 33.0f;
    constexpr float LAND = 22.0f / 33.0f;
    constexpr float DEATH_LAND = 22.0f / 54.0f;
    constexpr char ABDOMEN_CORE[] = "SpiderAbdomenCore";

    glm::vec2 XZ(glm::vec3 p) { return { p.x, p.z }; }

    class SceneryFilter final : public PxQueryFilterCallback {
    public:
        PxQueryHitType::Enum preFilter(const PxFilterData&, const PxShape* shape,
                                      const PxRigidActor*, PxHitFlags&) override {
            const bool obstacle = (shape->getQueryFilterData().word1 &
                (ENVIROMENT_OBSTACLE | ENVIROMENT_OBSTACLE_NO_DOG)) != 0;
            // The terrain height map supports the spider's feet, independently
            // of which heightfield tiles are active in PhysX.
            return obstacle && shape->getGeometry().getType() != PxGeometryType::eHEIGHTFIELD
                ? PxQueryHitType::eBLOCK : PxQueryHitType::eNONE;
        }

        PxQueryHitType::Enum postFilter(const PxFilterData&, const PxQueryHit&, const PxShape*,
                                       const PxRigidActor*) override {
            return PxQueryHitType::eBLOCK;
        }
    };

    const PxQueryFilterData SCENERY_QUERY(PxQueryFlag::eSTATIC | PxQueryFlag::ePREFILTER);

    bool HasSceneryClearance(glm::vec3 from, glm::vec3 to, float yaw, float scale, glm::vec3 size) {
        const glm::vec3 halfExtents = size * (0.5f * scale);
        const PxBoxGeometry box(Hell::Physics::GlmVec3toPxVec3(halfExtents));
        const glm::vec3 centerOffset(0.0f, halfExtents.y + 0.015f, 0.0f);
        const PxQuat rotation(yaw, PxVec3(0, 1, 0));
        const PxTransform start(Hell::Physics::GlmVec3toPxVec3(from + centerOffset), rotation);
        const PxTransform end(Hell::Physics::GlmVec3toPxVec3(to + centerOffset), rotation);
        SceneryFilter filter;
        auto* scene = Hell::Physics::GetPxScene();
        PxQueryFilterData overlapQuery = SCENERY_QUERY;
        overlapQuery.flags |= PxQueryFlag::eANY_HIT | PxQueryFlag::eNO_BLOCK;
        PxOverlapBuffer overlap;
        // Overlap detects a deck even when we approach the back of its triangles.
        if (scene->overlap(box, end, overlap, overlapQuery, &filter)) return false;

        const glm::vec3 displacement = to - from;
        const float distance = glm::length(displacement);
        if (distance <= 0.001f) return true;
        PxSweepBuffer hit;
        return !scene->sweep(box, start, Hell::Physics::GlmVec3toPxVec3(displacement / distance), distance,
            hit, PxHitFlag::eDEFAULT, SCENERY_QUERY, &filter);
    }

    glm::vec3 GroundPosition(glm::vec2 p, float fallbackHeight) {
        return { p.x, HeightMap::SampleSurfaceHeight(p.x, p.y).value_or(fallbackHeight - CLEARANCE) + CLEARANCE, p.y };
    }

    bool CanSee(glm::vec3 from, glm::vec3 feet) {
        return !CoarseWorldBVH::AnyHitWithDoors(from + glm::vec3(0.0f, 0.5f, 0.0f),
            feet + glm::vec3(0.0f, 0.8f, 0.0f));
    }

    bool HasClearStrike(glm::vec3 from, glm::vec3 feet) {
        if (!CanSee(from, feet)) return false;

        // The higher sight ray can see over a porch edge even when the deck
        // separates the spider's ground level from the player.
        const glm::vec3 floorOffset(0.0f, 0.10f, 0.0f);
        const glm::vec3 displacement = feet - from;
        const float distance = glm::length(displacement);
        if (distance <= 0.001f) return true;
        PxRaycastBuffer hit;
        SceneryFilter filter;
        return !Hell::Physics::GetPxScene()->raycast(Hell::Physics::GlmVec3toPxVec3(from + floorOffset),
            Hell::Physics::GlmVec3toPxVec3(displacement / distance), distance, hit,
            PxHitFlag::eMESH_BOTH_SIDES, SCENERY_QUERY, &filter);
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

    Player* FindTarget(glm::vec3 position, uint64_t currentId, uint64_t blockedId) {
        if (Session::GetGameMode() != GameMode::CAMPAIGN) return nullptr;
        if (auto* target = currentId != blockedId ? Session::GetPlayerById(currentId) : nullptr;
            target && target->IsAlive() && glm::distance(position, target->GetFootPosition()) <= LOSE_RADIUS) {
            return target;
        }

        Player* nearest = nullptr;
        float nearestDistance = DETECT_RADIUS;
        for (uint64_t id : Session::GetLocalPlayerIds()) {
            if (id == blockedId) continue;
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

    bool WouldHitPlayer(const glm::mat4& bodyPose, glm::vec3 displacement, float scale) {
        const float distance = glm::length(displacement);
        if (distance < 0.001f) return false;

        const PxTransform pose(Hell::Physics::GlmMat4ToPxMat44(bodyPose));
        const PxVec3 direction = Hell::Physics::GlmVec3toPxVec3(displacement / distance);
        const PxBoxGeometry box(Hell::Physics::GlmVec3toPxVec3(BODY_COLLIDER_HALF_EXTENTS * scale));
        for (uint64_t id : Session::GetLocalPlayerIds()) {
            auto* player = Session::GetPlayerById(id);
            if (!player || !player->IsAlive()) continue;
            const auto* shape = player->GetCharacterControllerShape();
            const auto* actor = player->GetCharacterControllerActor();
            if (!shape || !actor) continue;

            const PxTransform playerPose = PxShapeExt::getGlobalPose(*shape, *actor);
            PxSweepHit hit;
            if (PxGeometryQuery::sweep(direction, distance, box, pose, shape->getGeometry(), playerPose, hit)) {
                // Allow the spider to back away if the current pose already overlaps.
                if (hit.distance > 0.0f || direction.dot(playerPose.p - pose.p) > 0.0f) return true;
            }
        }
        return false;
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
    object->SetMeshMaterialByMeshName(ABDOMEN_CORE, "SpiderBlood");
    object->SetBlendingModeByMeshName(ABDOMEN_CORE, BlendingMode::DO_NOT_RENDER);
    ResetTransform(info);
    object->EnableRendering();
    Logging::Debug() << "Placed giant cave spider at " << info.position << "\n";
}

void Spider::CleanUp() {
    for (auto& leg : m_legs) leg.CleanUp();
    for (auto& shell : m_abdomenDebris) shell.CleanUp();
    RemoveBodyCollider();
    if (m_objectId) World::RemoveObjectById(m_objectId);
    if (m_animatorId) Animator::RemoveAnimatorInstance(m_animatorId);
    *this = Spider{};
}

void Spider::ResetTransform(const GenericAnimatedObjectCreateInfo& info) {
    if (!m_objectId) return;
    auto* object = World::GetSkinnedGameObjectByObjectId(m_objectId);
    if (!object) return;

    m_yaw = info.rotation.y;
    object->SetPosition(info.position);
    object->SetRotationX(info.rotation.x);
    object->SetRotationY(m_yaw);
    object->SetRotationZ(info.rotation.z);
    object->SetScale(info.scale);
    if (m_state == State::Dead) return;

    m_state = State::Patrol;
    m_targetId = 0;
    m_blockedTargetId = 0;
    m_blockedSeconds = 0.0f;
    m_retreatRemaining = 0.0f;
    m_lastMoveDirection = { std::sin(m_yaw), std::cos(m_yaw) };
    m_patrolIndex = 0;
    m_path.clear();
    m_pathRefresh = 0.0f;
    if (auto* animator = Animator::GetAnimatorInstanceByObjectId(m_animatorId)) {
        SetWalkRate(*animator, info.patrolOffsets.size() >= 2 ? PATROL_RATE : 0.0f);
        animator->Update(0.0f);
    }
    SyncBodyCollider(*object, info.scale);
    for (auto& leg : m_legs) leg.SyncHitbox(*object, m_ownerId, info.scale);
}

void Spider::Update(const GenericAnimatedObjectCreateInfo& info, float deltaTime) {
    if (!m_objectId || deltaTime <= 0.0f || info.scale <= 0.0f) return;
    for (auto& leg : m_legs) leg.UpdateDebris(deltaTime);
    for (auto& shell : m_abdomenDebris) shell.Update(deltaTime);
    auto* object = World::GetSkinnedGameObjectByObjectId(m_objectId);
    auto* animator = Animator::GetAnimatorInstanceByObjectId(m_animatorId);
    if (!object || !animator) return;

    if (m_state == State::Dead) {
        if (m_deathLayer != UINT32_MAX && m_deathBlend < 1.0f) {
            m_deathBlend = std::min(m_deathBlend + deltaTime / DEATH_BLEND_SECONDS, 1.0f);
            animator->SetAnimationLayerWeight(m_deathLayer, m_deathBlend);
            if (m_deathBlend == 1.0f) animator->SetAnimationLayerWeight(m_layer, 0.0f);
        }
        if (!m_deathSplashPlayed && m_deathLayer != UINT32_MAX && animator->GetAnimationPhase(m_deathLayer) >= DEATH_LAND) {
            m_deathSplashPlayed = true;
            PlayDeathLanding(*object);
        }
        return;
    }

    if (m_staggerRemaining > 0.0f) {
        m_staggerRemaining -= deltaTime;
    } else {
        UpdateBehavior(info, *object, *animator, deltaTime);
    }
    SyncBodyCollider(*object, info.scale);
    for (auto& leg : m_legs) leg.SyncHitbox(*object, m_ownerId, info.scale);
}

SpiderHitResult Spider::TakeHit(uint32_t damage, uint64_t attackerId, uint64_t physicsId, const glm::vec3& direction) {
    if (!m_objectId || m_state == State::Dead || damage == 0) return SpiderHitResult::Ignored;

    const auto leg = std::ranges::find_if(m_legs, [physicsId](const SpiderLeg& candidate) {
        return candidate.IsHit(physicsId);
    });
    if (leg != m_legs.end()) {
        auto* object = World::GetSkinnedGameObjectByObjectId(m_objectId);
        if (!object || !leg->TakeDamage(damage, *object, direction)) return SpiderHitResult::Hit;
        ++m_legsLost;
        m_state = State::Chase;
        m_staggerRemaining = LEG_LOSS_STAGGER;
        m_retreatRemaining = 0.0f;
        m_blockedSeconds = 0.0f;
        if (auto* animator = Animator::GetAnimatorInstanceByObjectId(m_animatorId)) {
            if (m_legsLost == LIMP_THRESHOLD) m_walkRate = -1.0f;
            SetWalkRate(*animator, 0.0f);
        }
        return SpiderHitResult::LegSevered;
    }

    m_health -= std::min(m_health, damage);
    if (m_health != 0) return SpiderHitResult::Hit;

    m_state = State::Dead;
    m_ruptureOnLanding = m_legsLost >= LUNGE_DISABLED_THRESHOLD || damage >= 50;
    RemoveBodyCollider();
    for (auto& attached : m_legs) attached.DisableHitbox();
    if (auto* animator = Animator::GetAnimatorInstanceByObjectId(m_animatorId)) {
        if (Hell::ResourceManager::GetAnimationPtr(DEATH)) {
            m_deathLayer = animator->CreateAnimationLayer();
            animator->SetAnimationLayerWeight(m_deathLayer, 0.0f);
            animator->PlayAnimation(m_deathLayer, DEATH, 1.0f);
        } else {
            SetWalkRate(*animator, 0.0f);
        }
    }
    CombatRewards::AwardDefeat(attackerId, m_ownerId, CombatRewards::DefeatType::Enemy);
    return SpiderHitResult::Killed;
}

void Spider::PlayDeathLanding(SkinnedGameObject& object) {
    const glm::vec3 center = object.GetNodeWorldPosition(m_ruptureOnLanding ? "Abdomen" : "Body");
    GameAudio::PlaySpiderLanding(center);
    bool split = false;
    if (m_ruptureOnLanding) {
        const float scale = object.GetScale().x;
        const glm::vec3 right = glm::normalize(glm::vec3(object.GetNodeWorldMatrix("Abdomen")[0]));
        const glm::vec3 rear = -glm::normalize(glm::vec3(object.GetModelMatrix()[2]));
        constexpr const char* meshes[] = { "SpiderAbdomenL", "SpiderAbdomenR" };
        for (size_t i = 0; i < m_abdomenDebris.size(); ++i) {
            auto* current = World::GetSkinnedGameObjectByObjectId(m_objectId);
            if (!current) break;
            const float side = i == 0 ? -1.0f : 1.0f;
            const glm::vec3 lateral = right * side;
            Hell::Transform pose;
            pose.position = center + (lateral * 0.14f + rear * 0.23f) * scale;
            pose.rotation.y = m_yaw;
            split |= m_abdomenDebris[i].Detach(*current, meshes[i], pose, glm::vec3(0.22f, 0.22f, 0.40f) * scale,
                0.28f, lateral * 0.78f + glm::vec3(0, 0.34f, 0) + rear * 0.35f, {2.0f, side * 4.5f, side * 6.0f});
        }
        if (split) {
            if (auto* current = World::GetSkinnedGameObjectByObjectId(m_objectId)) {
                current->SetBlendingModeByMeshName(ABDOMEN_CORE, BlendingMode::DEFAULT);
            }
        }
    }
    SpiderBlood::SpawnHit(center, {0, 1, 0}, split ? SpiderBlood::Burst::Rupture : SpiderBlood::Burst::Landing);
}

void Spider::UpdateBehavior(const GenericAnimatedObjectCreateInfo& info, SkinnedGameObject& object,
                           AnimatorInstance& animator, float deltaTime) {
    if (m_state == State::Lunge) {
        UpdateLunge(object, animator, info.scale, deltaTime);
        return;
    }

    const float injurySpeed = SPEED_BY_LEGS_LOST[m_legsLost];
    if (injurySpeed == 0.0f) {
        SetWalkRate(animator, 0.0f);
        return;
    }

    if (m_retreatRemaining > 0.0f) {
        const float rate = PATROL_RATE * injurySpeed;
        const float step = std::min(m_retreatRemaining, WALK_SPEED * rate * info.scale * deltaTime);
        const bool moved = Move(object, m_retreatDirection * step, info.scale);
        m_retreatRemaining = moved ? m_retreatRemaining - step : 0.0f;
        SetWalkRate(animator, moved ? -rate : 0.0f);
        return;
    }

    if (m_blockedTargetId) {
        const auto* blocked = Session::GetPlayerById(m_blockedTargetId);
        if (!blocked || glm::distance(blocked->GetFootPosition(), m_blockedTargetPosition) >= TARGET_MOVE_TO_RETRY) {
            m_blockedTargetId = 0;
        }
    }

    const glm::vec3 position = object.GetPosition();
    Player* target = m_hasLunge ? FindTarget(position, m_targetId, m_blockedTargetId) : nullptr;
    const uint64_t targetId = target ? target->GetPlayerId() : 0;
    if (targetId != m_targetId) {
        m_targetId = targetId;
        m_blockedSeconds = 0.0f;
        m_path.clear();
        m_pathRefresh = 0.0f;
    }
    m_state = target ? State::Chase : State::Patrol;

    glm::vec3 destination;
    if (target) {
        const glm::vec3 feet = target->GetFootPosition();
        const glm::vec2 toTarget = XZ(feet - position);
        const float distance = glm::length(toTarget);
        if (m_legsLost < LUNGE_DISABLED_THRESHOLD && distance <= ATTACK_RADIUS &&
            std::abs(feet.y - position.y) <= MAX_LEVEL_DIFFERENCE && HasClearStrike(position, feet)) {
            const glm::vec2 direction = distance > 0.001f ? toTarget / distance : glm::vec2(std::sin(m_yaw), std::cos(m_yaw));
            const bool turned = Face(direction, object, deltaTime);
            if (glm::dot(direction, glm::vec2(std::sin(m_yaw), std::cos(m_yaw))) < 0.95f) {
                if (turned) {
                    m_blockedSeconds = 0.0f;
                    SetWalkRate(animator, 0.0f);
                } else {
                    WaitAfterBlockedMove(target, object, animator, deltaTime);
                }
                return;
            }
            const float travel = std::clamp(distance - 0.55f, 0.0f, 1.75f);
            const auto landing = GroundPosition(XZ(position) + direction * travel, position.y);
            if (CanCross(position, landing, info.scale) &&
                HasSceneryClearance(position, position, m_yaw, info.scale, LUNGE_CLEARANCE_SIZE) &&
                HasSceneryClearance(position, landing, m_yaw, info.scale, LUNGE_CLEARANCE_SIZE)) {
                m_blockedSeconds = 0.0f;
                StartLunge(animator, direction, travel);
                return;
            }
        }
        destination = GroundPosition(XZ(feet), position.y);
    } else {
        const auto& route = info.patrolOffsets;
        if (route.size() < 2) {
            SetWalkRate(animator, 0.0f);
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
        WaitAfterBlockedMove(target, object, animator, deltaTime);
        return;
    }
    const glm::vec2 displacement = XZ(*waypoint - position);
    const float distance = glm::length(displacement);
    if (distance <= 0.001f) {
        WaitAfterBlockedMove(target, object, animator, deltaTime);
        return;
    }

    const glm::vec2 direction = displacement / distance;
    const float rate = (m_state == State::Chase ? CHASE_RATE : PATROL_RATE) * injurySpeed;
    Face(direction, object, deltaTime);
    const float step = std::min(distance, WALK_SPEED * rate * info.scale * deltaTime);
    if (!Move(object, direction * step, info.scale)) {
        WaitAfterBlockedMove(target, object, animator, deltaTime);
        return;
    }
    m_lastMoveDirection = direction;
    m_blockedSeconds = 0.0f;
    SetWalkRate(animator, rate);
}

void Spider::WaitAfterBlockedMove(Player* target, SkinnedGameObject& object, AnimatorInstance& animator, float deltaTime) {
    SetWalkRate(animator, 0.0f);
    m_blockedSeconds += deltaTime;
    if (m_blockedSeconds < BLOCKED_SECONDS) return;

    if (target) {
        // A player standing on the same blocked spot would otherwise restart
        // the chase as soon as the spider stepped back.
        m_blockedTargetId = target->GetPlayerId();
        m_blockedTargetPosition = target->GetFootPosition();
        m_targetId = 0;
    }
    m_state = State::Patrol;
    m_path.clear();
    m_pathRefresh = 0.0f;
    m_blockedSeconds = 0.0f;

    const glm::vec3 position = object.GetPosition();
    const float scale = object.GetScale().x;
    const glm::vec2 side(-m_lastMoveDirection.y, m_lastMoveDirection.x);
    const glm::vec2 candidates[] = { -m_lastMoveDirection, side, -side };
    for (const glm::vec2 direction : candidates) {
        const auto end = GroundPosition(XZ(position) + direction * RETREAT_DISTANCE, position.y);
        if (!CanCross(position, end, scale) ||
            !HasSceneryClearance(position, end, m_yaw, scale, WALK_CLEARANCE_SIZE) ||
            WouldHitPlayer(GetBodyPose(object), end - position, scale)) continue;

        // Prefer space to turn over backing down a wall where the same turn still catches.
        const bool roomToTurn = HasSceneryClearance(end, end, 0.0f, scale, TURN_CLEARANCE_SIZE);
        if (m_retreatRemaining == 0.0f || roomToTurn) {
            m_retreatDirection = direction;
            m_retreatRemaining = RETREAT_DISTANCE;
        }
        if (roomToTurn) break;
    }
}

glm::mat4 Spider::GetBodyPose(SkinnedGameObject& object) const {
    const glm::vec3 center = (object.GetNodeWorldPosition("Body") + object.GetNodeWorldPosition("Abdomen")) * 0.5f;
    const glm::vec3 forward(std::sin(m_yaw), 0.0f, std::cos(m_yaw));
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::cross(up, forward);
    return glm::mat4(glm::vec4(right, 0.0f), glm::vec4(up, 0.0f),
        glm::vec4(forward, 0.0f), glm::vec4(center - forward * (0.12f * object.GetScale().x), 1.0f));
}

void Spider::SyncBodyCollider(SkinnedGameObject& object, float scale) {
    if (m_bodyColliderId && scale != m_colliderScale) {
        RemoveBodyCollider();
    }
    if (scale <= 0.0f) return;

    const glm::mat4 pose = GetBodyPose(object);
    if (m_bodyColliderId) {
        Hell::Physics::SetRigidDynamicGlobalPose(m_bodyColliderId, pose);
        return;
    }

    const PhysicsFilterData filterData{
        .raycastGroup = RaycastGroup::RAYCAST_ENABLED,
        .collisionGroup = CollisionGroup::ENVIROMENT_OBSTACLE,
        .collidesWith = CollisionGroup::CHARACTER_CONTROLLER,
    };
    m_bodyColliderId = Hell::Physics::CreateRigidDynamicFromBoxExtents(pose,
        BODY_COLLIDER_HALF_EXTENTS * (2.0f * scale), true, 1.0f, filterData, glm::mat4(1.0f));
    m_colliderScale = scale;
    Hell::Physics::SetRigidDynamicUserData(m_bodyColliderId, { m_bodyColliderId, m_ownerId, PhysicsType::RIGID_DYNAMIC });
}

void Spider::RemoveBodyCollider() {
    if (!m_bodyColliderId) return;
    if (auto* body = Hell::Physics::GetRigidDynamicById(m_bodyColliderId)) {
        // Stop this frame's queries before the physics system frees the actor.
        for (auto* shape : body->GetPxShapes()) shape->setFlag(PxShapeFlag::eSCENE_QUERY_SHAPE, false);
    }
    Hell::Physics::MarkRigidDynamicForRemoval(m_bodyColliderId);
    m_bodyColliderId = 0;
}

void Spider::StartLunge(AnimatorInstance& animator, glm::vec2 direction, float travel) {
    m_state = State::Lunge;
    m_walkRate = -1.0f;
    m_lungeDirection = direction;
    m_lungeTravel = travel;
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
                std::abs(feet.y - position.y) <= MAX_LEVEL_DIFFERENCE && HasClearStrike(position, feet)) {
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

bool Spider::Face(glm::vec2 direction, SkinnedGameObject& object, float deltaTime) {
    const float delta = Hell::Math::WrapRadians(std::atan2(direction.x, direction.y) - m_yaw);
    const float limit = TURN_RATE * deltaTime;
    const float yaw = Hell::Math::WrapRadians(m_yaw + std::clamp(delta, -limit, limit));
    const glm::vec3 position = object.GetPosition();
    if (yaw == m_yaw) return true;
    if (!HasSceneryClearance(position, position, yaw, object.GetScale().x, WALK_CLEARANCE_SIZE)) return false;
    m_yaw = yaw;
    object.SetRotationY(m_yaw);
    return true;
}

void Spider::SetWalkRate(AnimatorInstance& animator, float rate) {
    if (rate == m_walkRate) return;
    const char* animation = m_legsLost >= LIMP_THRESHOLD && Hell::ResourceManager::GetAnimationPtr(LIMP) ? LIMP : WALK;
    animator.PlayAndLoopAnimation(m_layer, animation, rate);
    m_walkRate = rate;
}

bool Spider::Move(SkinnedGameObject& object, glm::vec2 displacement, float scale) {
    const glm::vec3 position = object.GetPosition();
    const glm::vec2 next = XZ(position) + displacement;
    const auto ground = HeightMap::SampleSurfaceHeight(next.x, next.y);
    if (!ground) return false;
    const glm::vec3 target(next.x, *ground + CLEARANCE, next.y);
    if (!CanCross(position, target, scale)) return false;
    const glm::vec3 clearanceSize = m_state == State::Lunge ? LUNGE_CLEARANCE_SIZE : WALK_CLEARANCE_SIZE;
    if (!HasSceneryClearance(position, target, m_yaw, scale, clearanceSize)) return false;
    if (m_bodyColliderId && WouldHitPlayer(GetBodyPose(object), target - position, scale)) return false;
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
