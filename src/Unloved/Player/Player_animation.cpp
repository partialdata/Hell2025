#include "Player.h"

#include "Unloved/Bible/Bible.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"
#include "Unloved/Systems/Animator/Animator.h"

namespace Unloved {

    void Player::UpdateWorldWeaponPose() {
        float pumpPoseWeight = 0.0f;
        if (GetCurrentWeaponAction() == WeaponAction::DRAWING_WITH_SHOTGUN_PUMP) {
            if (const auto* animator = GetViewWeaponAnimatorInstance()) {
                const float phase = animator->GetAnimationPhase(m_viewWeaponAnimationLayerIndex);
                // Establish the grip before the pump moves and release once it rests.
                pumpPoseWeight = glm::smoothstep(0.04f, 0.28f, phase) * (1.0f - glm::smoothstep(0.72f, 0.98f, phase));
            }
        }
        m_animatedHumanoid.UpdateWeaponAttachment(GetViewWeaponSkinnedGameObject(), pumpPoseWeight);
    }

    void Player::PlayViewWeaponAnimation(Bible::AnimationSlot animationSlot, float speed) {
        WeaponInfo* weaponInfo = GetCurrentWeaponInfo();
        SkinnedGameObject* viewWeapon = GetViewWeaponSkinnedGameObject();
        AnimatorInstance* animatorInstance = Animator::GetAnimatorInstanceByObjectId(m_viewWeaponAnimatorInstanceId);

        if (!weaponInfo) return;
        if (!viewWeapon) return;
        if (!animatorInstance) return;

        viewWeapon->SetAnimationModeToAnimated();
        animatorInstance->PlayAnimation(m_viewWeaponAnimationLayerIndex, Bible::GetAnimation(weaponInfo->viewWeaponAnimationProfile, animationSlot), speed);
        animatorInstance->Update(0.0f);
    }

    void Player::PlayAndLoopViewWeaponAnimation(Bible::AnimationSlot animationSlot, float speed) {
        WeaponInfo* weaponInfo = GetCurrentWeaponInfo();
        SkinnedGameObject* viewWeapon = GetViewWeaponSkinnedGameObject();
        AnimatorInstance* animatorInstance = Animator::GetAnimatorInstanceByObjectId(m_viewWeaponAnimatorInstanceId);

        if (!weaponInfo) return;
        if (!viewWeapon) return;
        if (!animatorInstance) return;

        viewWeapon->SetAnimationModeToAnimated();
        animatorInstance->PlayAndLoopAnimation(m_viewWeaponAnimationLayerIndex, Bible::GetAnimation(weaponInfo->viewWeaponAnimationProfile, animationSlot), speed);
    }

    bool Player::IsViewWeaponAnimationComplete() {
        AnimatorInstance* animatorInstance = Animator::GetAnimatorInstanceByObjectId(m_viewWeaponAnimatorInstanceId);
        if (!animatorInstance) return true;

        return animatorInstance->IsAnimationComplete(m_viewWeaponAnimationLayerIndex);
    }

    uint32_t Player::GetViewWeaponAnimationFrameNumber() {
        AnimatorInstance* animatorInstance = Animator::GetAnimatorInstanceByObjectId(m_viewWeaponAnimatorInstanceId);
        if (!animatorInstance) return 0;

        return animatorInstance->GetAnimationFrameNumber(m_viewWeaponAnimationLayerIndex);
    }

    bool Player::IsViewWeaponAnimationPastFrameNumber(uint32_t frameNumber) {
        return GetViewWeaponAnimationFrameNumber() > frameNumber;
    }

    void Player::PlayCharacterWeaponAnimation(Bible::AnimationSlot animationSlot) {
        m_animatedHumanoid.PlayCharacterWeaponAnimation(animationSlot);
    }

    void Player::PlayAndLoopCharacterWeaponAnimation(Bible::AnimationSlot animationSlot) {
        m_animatedHumanoid.PlayAndLoopCharacterWeaponAnimation(animationSlot);
    }

}
