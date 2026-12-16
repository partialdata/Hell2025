#include "BulletSystem.h"

#include "BulletHit.h"

#include "Hell/Input.h"
#include "Hell/Physics/Physics.h"
#include "Hell/Time.h"
#include "Unloved/ObjectId.h"
#include "Unloved/Session/Session.h"
#include "Unloved/Systems/WorldBVH/WorldBVH.h"

#include <iostream>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace Input = Hell::Input;

namespace Unloved::BulletSystem {
    std::vector<Bullet> g_bullets;
    Hell::SlotMap<BulletTrail> g_bulletTrails;
    std::vector<BulletTrailParticle> g_bulletTrailParticles;

    struct HitGroup {
        std::unordered_set<uint64_t> objectIds;
        std::unordered_set<uint64_t> physicsIds;
        uint64_t lastTouchedUpdate = 0;
    };

    constexpr uint64_t HIT_GROUP_RETENTION_UPDATES = 120;
    uint64_t g_nextHitGroupId = 1;
    uint64_t g_updateCount = 0;
    std::unordered_map<uint64_t, HitGroup> g_hitGroups;

    void UpdateBulletTrails(float deltaTime);
    void UpdateBulletTrailParticles(float deltaTime);

    bool RegisterHit(const Bullet& bullet, uint64_t objectId, uint64_t physicsId) {
        const uint64_t hitGroupId = bullet.GetHitGroupId();
        if (hitGroupId == 0) return true;

        HitGroup& hitGroup = g_hitGroups[hitGroupId];
        hitGroup.lastTouchedUpdate = g_updateCount;

        if (objectId != 0) {
            return hitGroup.objectIds.insert(objectId).second;
        }
        return hitGroup.physicsIds.insert(physicsId).second;
    }

    void RemoveExpiredHitGroups() {
        for (auto it = g_hitGroups.begin(); it != g_hitGroups.end();) {
            const bool expired = g_updateCount > it->second.lastTouchedUpdate + HIT_GROUP_RETENTION_UPDATES;
            if (expired) {
                it = g_hitGroups.erase(it);
            }
            else {
                ++it;
            }
        }
    }

    uint64_t CreateHitGroup() {
        const uint64_t hitGroupId = g_nextHitGroupId++;
        if (g_nextHitGroupId == 0) g_nextHitGroupId = 1;
        return hitGroupId;
    }

    void AddBullet(BulletCreateInfo createInfo, uint64_t parentBulletTrailId) {
        g_bullets.push_back(Bullet(createInfo, parentBulletTrailId));
    }

    void AddBulletTrail(BulletCreateInfo createInfo) {
        const uint64_t id = Unloved::GetNextObjectId(ObjectType::BULLET_TRAIL);
        g_bulletTrails.emplace_with_id(id, id, createInfo);
    }

    bool RemoveBulletTrail(uint64_t objectId) {
        if (!g_bulletTrails.contains(objectId)) {
            return false;
        }

        g_bulletTrails.get(objectId)->CleanUp();
        g_bulletTrails.erase(objectId);
        return true;
    }

    std::vector<Bullet>& GetBullets() {
        return g_bullets;
    }

    Hell::SlotMap<BulletTrail>& GetBulletTrails() {
        return g_bulletTrails;
    }

    std::vector<BulletTrailParticle>& GetBulletTrailParticles() {
        return g_bulletTrailParticles;
    }

    static std::optional<BulletHit> TraceBullet(const Bullet& bullet) {
        std::vector<PxRigidActor*> ignoredActors;
        for (int i = 0; i < Session::GetLocalPlayerCount(); ++i) {
            if (Player* player = Session::GetLocalPlayerByViewportIndex(i)) {
                if (PxRigidDynamic* controller = player->GetCharacterControllerActor()) {
                    ignoredActors.push_back(controller);
                }
            }
        }

        if (Player* owner = Session::GetPlayerById(bullet.GetOwnerObjectId())) {
            const auto ragdollActors = Hell::Physics::GetRagdollPxRigidActors(owner->GetRagdollId());
            ignoredActors.insert(ignoredActors.end(), ragdollActors.begin(), ragdollActors.end());
        }

        const glm::vec3 origin = bullet.GetOrigin();
        const glm::vec3 direction = bullet.GetDirection();
        const float length = bullet.GetRayLength();
        const PhysXRayResult physics = Hell::Physics::CastPhysXRay(origin, direction, length, false, ignoredActors);
        const BvhRayResult mesh = WorldBVH::ClosestHit(origin, direction, length);

        // A tie uses the mesh hit so its local node is available for decals.
        if (physics.hitFound && (!mesh.hitFound || glm::distance(physics.hitPosition, origin) < mesh.distanceToHit)) {
            return BulletHit{
                .objectId = physics.userData.objectId,
                .physicsId = physics.userData.physicsId,
                .position = physics.hitPosition,
                .normal = physics.hitNormal,
            };
        }
        if (mesh.hitFound) {
            return BulletHit{
                .objectId = mesh.objectId,
                .localMeshNodeIndex = static_cast<int32_t>(mesh.localMeshNodeIndex),
                .position = mesh.hitPosition,
                .normal = mesh.hitNormal,
            };
        }
        return std::nullopt;
    }

    void Update() {
        ++g_updateCount;
        RemoveExpiredHitGroups();

        std::vector<Bullet>& bullets = GetBullets();
        std::vector<Bullet> newBullets;

        for (const Bullet& bullet : bullets) {
            const auto hit = TraceBullet(bullet);
            if (!hit || !RegisterHit(bullet, hit->objectId, hit->physicsId)) continue;

            BulletHitFeedback::SpawnImpactBlood(*hit);
            BulletImpact::Apply(bullet, *hit);

            const ObjectType hitType = GetObjectIdType(hit->objectId);
            if (hitType == ObjectType::WATER_PLANE_TOP) {
                BulletCreateInfo continuation = bullet.GetCreateInfo();
                continuation.origin = hit->position + bullet.GetDirection() * 0.1f;
                AddBulletTrail(continuation);
            }
            if (hitType == ObjectType::WATER_PLANE_BOTTOM) {
                BulletCreateInfo continuation = bullet.GetCreateInfo();
                continuation.origin = hit->position + bullet.GetDirection() * 0.1f;
                continuation.rayLength = 1000.0f;
                newBullets.emplace_back(continuation);
                std::cout << "Spawning a new bullet exiting the ocean\n";
            }

            if (bullet.GetParentBulletTrailId() != 0) {
                RemoveBulletTrail(bullet.GetParentBulletTrailId());
            }

            if (BulletHitFeedback::PlaySurfaceImpact(bullet, *hit)) {
                BulletCreateInfo continuation = bullet.GetCreateInfo();
                continuation.origin = hit->position + bullet.GetDirection() * glm::vec3(0.05f);
                newBullets.emplace_back(continuation);
            }
        }

        // Continue water exits and glass follow-throughs on the next update.
        bullets = newBullets;

        const float deltaTime = Hell::Time::DeltaTime();
        if (Input::KeyPressed(HELL_KEY_E)) {
            g_bulletTrails.clear();
            g_bulletTrailParticles.clear();
        }
        UpdateBulletTrails(deltaTime);
        UpdateBulletTrailParticles(deltaTime);
    }


    void UpdateBulletTrails(float deltaTime) {
        for (BulletTrail& bulletTrail : g_bulletTrails) {
            bulletTrail.Update(deltaTime);

            // Remove bullet if it traveled its max distance
            if (bulletTrail.m_distanceTraveled >= bulletTrail.m_maxDistance) {
                RemoveBulletTrail(bulletTrail.m_objectId);
            }
        }
    }

    void UpdateBulletTrailParticles(float deltaTime) {
        return;

        // THIS IS ALL DONE ON THE GPU NOIW
        // THIS IS ALL DONE ON THE GPU NOIW
        // THIS IS ALL DONE ON THE GPU NOIW
        // THIS IS ALL DONE ON THE GPU NOIW

        for (int i = 0; i < g_bulletTrailParticles.size();) {
            BulletTrailParticle& particle = g_bulletTrailParticles[i];

            // Water resistance
            particle.velocity *= 0.95f;
            particle.rotationalVelocity *= 0.98f;
            particle.lifeTime += deltaTime;

            // Remove if lifetime exceeds some value
            if (particle.lifeTime > 0.4f) {
                g_bulletTrailParticles.erase(g_bulletTrailParticles.begin() + i);
                continue;
            }
            else {
                i++;
            }

            // Step physics
            particle.position += particle.velocity * deltaTime;
            particle.rotation += particle.rotationalVelocity * deltaTime;
        }
    }

    void CleanUp() {
        for (BulletTrail& bulletTrail : g_bulletTrails) {
            bulletTrail.CleanUp();
        }

        g_bullets.clear();
        g_bulletTrails.clear();
        g_bulletTrailParticles.clear();
        g_hitGroups.clear();
        g_nextHitGroupId = 1;
        g_updateCount = 0;
    }
}
