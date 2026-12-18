#include "BulletHit.h"
#include "Bullet.h"

#include "Hell/Physics/Physics.h"
#include "Unloved/Characters/Enemies/Dobermann/Dobermann.h"
#include "Unloved/Characters/Enemies/Kangaroo/Kangaroo.h"
#include "Unloved/Characters/Enemies/Shark/Shark.h"
#include "Unloved/Config/PhysicsConfig.h"
#include "Unloved/ObjectId.h"
#include "Unloved/Objects/Props/GenericAnimatedObject.h"
#include "Unloved/Objects/Props/GenericObject.h"
#include "Unloved/Objects/Props/PickUp.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"
#include "Unloved/Session/Session.h"
#include "Unloved/Systems/Blood/SpiderBlood.h"
#include "Unloved/Systems/GameAudio/GameAudio.h"
#include "Unloved/World/World.h"

namespace Unloved::BulletImpact {
    namespace {
        using BulletHitFeedback::FleshTarget;
        using BulletHitFeedback::PlayFleshImpact;

        void ApplyRagdollImpulse(const Bullet& bullet, const BulletHit& hit, bool wakeIfDisabled) {
            const auto& settings = Config::Physics::GetSettings();
            const glm::vec3 impulse = bullet.GetDirection() * bullet.GetImpactImpulse();
            Hell::Physics::AddImpulseToRagdoll(hit.physicsId, impulse * settings.ragdollImpactTranslationScale, wakeIfDisabled);
            Hell::Physics::AddImpulseAtPositionToRagdoll(hit.physicsId, impulse * settings.ragdollImpactRotationScale, hit.position, wakeIfDisabled);
        }

        void FinishEnemyHit(const Bullet& bullet, const BulletHit& hit, bool dead) {
            if (dead) ApplyRagdollImpulse(bullet, hit, false);
            PlayFleshImpact(bullet, hit, FleshTarget::Enemy);
        }

        void HitPlayer(Player& player, const Bullet& bullet, const BulletHit& hit) {
            Ragdoll* ragdoll = player.GetRagdoll();
            if (!ragdoll) return;

            const std::string& boneName = ragdoll->GetBoneNameByPhysicsId(hit.physicsId);
            if (boneName == "CC_Base_Head" || boneName == "head") {
                player.Kill(bullet.GetOwnerObjectId(), true);
            }
            else {
                player.GiveDamage(bullet.GetDamage(), bullet.GetOwnerObjectId());
            }

            if (player.IsDead()) ApplyRagdollImpulse(bullet, hit, false);
            PlayFleshImpact(bullet, hit, FleshTarget::Player);
        }

        void HitStandaloneRagdoll(const Bullet& bullet, const BulletHit& hit) {
            for (SkinnedGameObject& object : World::GetSkinnedGameObjects()) {
                if (object.GetOwnerObjectId() != hit.objectId) continue;

                object.SetAnimationModeToRagdoll();
                break;
            }
            PlayFleshImpact(bullet, hit, FleshTarget::StandaloneRagdoll);
            ApplyRagdollImpulse(bullet, hit, true);
        }

        void ApplyCharacterHit(const Bullet& bullet, const BulletHit& hit, ObjectType type) {
            switch (type) {
                case ObjectType::DOBERMANN:
                    if (Dobermann* target = World::GetDobermannByObjectId(hit.objectId)) {
                        target->TakeDamage(bullet.GetDamage(), bullet.GetOwnerObjectId());
                        FinishEnemyHit(bullet, hit, target->IsDead());
                    }
                    break;
                case ObjectType::KANGAROO:
                    if (Kangaroo* target = World::GetKangarooByObjectId(hit.objectId)) {
                        target->GiveDamage(bullet.GetDamage(), bullet.GetOwnerObjectId());
                        FinishEnemyHit(bullet, hit, target->IsDead());
                    }
                    break;
                case ObjectType::SHARK:
                    if (Shark* target = World::GetSharkByObjectId(hit.objectId)) {
                        target->GiveDamage(bullet.GetOwnerObjectId(), bullet.GetDamage());
                        FinishEnemyHit(bullet, hit, target->IsDead());
                    }
                    break;
                case ObjectType::PLAYER:
                    if (Player* target = Session::GetPlayerById(hit.objectId)) HitPlayer(*target, bullet, hit);
                    break;
                case ObjectType::SKINNED_GAME_OBJECT:
                    if (const SkinnedGameObject* object = World::GetSkinnedGameObjectByObjectId(hit.objectId)) {
                        Player* owner = Session::GetPlayerById(object->GetOwnerObjectId());
                        if (owner && owner->GetAnimatedHumanoid().GetBodySkinnedGameObjectId() == hit.objectId) {
                            HitPlayer(*owner, bullet, hit);
                        }
                    }
                    break;
                case ObjectType::RAGDOLL_STANDALONE:
                    HitStandaloneRagdoll(bullet, hit);
                    break;
                default:
                    break;
            }
        }
    }

    void Apply(const Bullet& bullet, const BulletHit& hit) {
        const ObjectType type = GetObjectIdType(hit.objectId);
        if (type == ObjectType::GENERIC_ANIMATED_OBJECT) {
            auto* target = World::GetGenericAnimatedObjectById(hit.objectId);
            if (target && target->GetType() == GenericAnimatedObjectType::CAVE_SPIDER) {
                const auto impact = target->TakeSpiderHit(bullet.GetDamage(), bullet.GetOwnerObjectId(),
                    hit.physicsId, bullet.GetDirection());
                if (impact != SpiderHitResult::Ignored) {
                    auto burst = SpiderBlood::Burst::Hit;
                    if (impact == SpiderHitResult::LegSevered) burst = SpiderBlood::Burst::Sever;
                    if (impact == SpiderHitResult::Killed) burst = SpiderBlood::Burst::Death;
                    SpiderBlood::SpawnHit(hit.position, hit.normal, burst);
                    if (impact == SpiderHitResult::LegSevered) GameAudio::PlaySpiderLegSnap(hit.position);
                    else GameAudio::TryPlayFleshImpactAudio();
                }
                return;
            }
        }
        BulletHitFeedback::SpawnImpactBlood(hit);
        const auto physicsType = Hell::Physics::GetPhysicsObjectType(hit.physicsId);
        ApplyCharacterHit(bullet, hit, type);

        const glm::vec3 impulse = bullet.GetDirection() * bullet.GetImpactImpulse();
        if (physicsType == Hell::Physics::PhysicsObjectType::RIGID_DYNAMIC) {
            Hell::Physics::AddImpulseAtPositionToRigidDynamic(hit.physicsId, impulse, hit.position);
        }
        else if (type == ObjectType::PICK_UP) {
            if (PickUp* object = World::GetPickUpByObjectId(hit.objectId)) {
                object->GetMeshNodes().AddImpulseAtPositionToPhysics(impulse, hit.position);
            }
        }
        else if (type == ObjectType::GENERIC_OBJECT) {
            if (GenericObject* object = World::GetGenericObjectById(hit.objectId)) {
                object->GetMeshNodes().AddImpulseAtPositionToPhysics(impulse, hit.position);
            }
        }
    }
}
