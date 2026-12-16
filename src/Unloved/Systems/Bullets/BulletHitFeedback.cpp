#include "BulletHit.h"
#include "Bullet.h"

#include "Hell/Physics/Physics.h"
#include "Unloved/Objects/Interior/Piano.h"
#include "Unloved/Objects/Renderables/MeshNodes.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Systems/Blood/BloodSystem.h"
#include "Unloved/Systems/BloodOLD/BloodSystemOLD.h"
#include "Unloved/Systems/GameAudio/GameAudio.h"
#include "Unloved/World/World.h"

#include <glm/geometric.hpp>

namespace Unloved::BulletHitFeedback {
    void SpawnImpactBlood(const BulletHit& hit) {
        const glm::vec3 forward = glm::normalize(hit.normal * glm::vec3(1.0f, 0.0f, 1.0f));
        BloodSystem::SpawnVatBlood(hit.position, forward, 0.05f, hit.objectId);
    }

    void PlayFleshImpact(const Bullet& bullet, const BulletHit& hit, FleshTarget target) {
        if (target == FleshTarget::Enemy) {
            BloodSystemOLD::AddBloodVAT(hit.position, -bullet.GetDirection());
            GameAudio::TryPlayFleshImpactAudio();
        }
        else {
            const glm::vec3 direction = target == FleshTarget::StandaloneRagdoll
                ? bullet.GetDirection() : -bullet.GetDirection();
            GameAudio::TryPlayFleshImpactAudio();
            BloodSystemOLD::AddBloodVAT(hit.position, direction);
        }
    }

    bool PlaySurfaceImpact(const Bullet& bullet, const BulletHit& hit) {
        bool continueThroughGlass = false;
        const MeshNode* meshNode = World::GetMeshNodeByObjectIdAndLocalNodeIndex(hit.objectId, hit.localMeshNodeIndex);
        if (bullet.CreatesDecals() &&
            ((meshNode && meshNode->decalType != DecalType::UNDEFINED) ||
             Hell::Physics::GetRigidStaitcById(hit.physicsId))) {
            DecalCreateInfo decal;
            decal.surfaceHitPosition = hit.position;
            decal.surfaceHitNormal = hit.normal;
            decal.parentObjectId = hit.objectId;
            decal.localMeshNodeIndex = hit.localMeshNodeIndex;
            World::AddDecal(decal);

            if (meshNode && (meshNode->blendingMode == BlendingMode::GLASS || meshNode->blendingMode == BlendingMode::MIRROR)) {
                decal.surfaceHitNormal = -decal.surfaceHitNormal;
                World::AddDecal(decal);
                GameAudio::PlayGlassHitAudio();
                continueThroughGlass = meshNode->blendingMode == BlendingMode::GLASS &&
                    bullet.CreatesFolloWThroughBulletOnGlassHit();
            }
        }

        if (bullet.PlaysPiano()) {
            if (Piano* piano = World::GetPianoByObjectId(hit.objectId)) {
                piano->TriggerInternalNoteFromExternalBulletHit(hit.position);
            }
        }

        if (bullet.CreatesDecalTexturePaintedWounds()) {
            DecalPaintingInfo painting;
            painting.rayOrigin = bullet.GetOrigin();
            painting.rayDirection = bullet.GetDirection();
            RenderDataManager::SubmitDecalPaintingInfo(painting);
        }
        return continueThroughGlass;
    }
}
