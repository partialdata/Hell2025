#pragma once

#include <glm/vec3.hpp>

#include <cstdint>

struct Bullet;

namespace Unloved {
    struct BulletHit {
        uint64_t objectId = 0;
        uint64_t physicsId = 0;
        int32_t localMeshNodeIndex = -1;
        glm::vec3 position{0.0f};
        glm::vec3 normal{0.0f};
    };

    namespace BulletImpact {
        void Apply(const Bullet& bullet, const BulletHit& hit);
    }

    namespace BulletHitFeedback {
        enum class FleshTarget { Enemy, Player, StandaloneRagdoll };

        void SpawnImpactBlood(const BulletHit& hit);
        void PlayFleshImpact(const Bullet& bullet, const BulletHit& hit, FleshTarget target);
        // Returns true if the bullet should continue through glass.
        bool PlaySurfaceImpact(const Bullet& bullet, const BulletHit& hit);
    }
}
