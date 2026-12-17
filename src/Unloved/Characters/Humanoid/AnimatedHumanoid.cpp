#include "AnimatedHumanoid.h"

#include "Hell/Common/Enum.h"
#include "Hell/Logging.h"
#include "Hell/Physics/Ragdoll/Ragdoll.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Unloved/Bible/Bible.h"
#include "Unloved/Debug/DebugDraw.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"
#include "Unloved/Systems/Animator/Animator.h"
#include "Unloved/World/World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Unloved {
namespace {
    constexpr const char* RIGHT_HAND_NODE = "hand_R";
    constexpr const char* LEFT_HAND_NODE = "hand_L";
    constexpr const char* SHOTGUN_PUMP_NODE = "Pumpslide";
    constexpr std::array<Bible::AnimationSlot, 5> REQUIRED_LOCOMOTION_ANIMATION_SLOTS = {
        Bible::AnimationSlot::IDLE,
        Bible::AnimationSlot::WALK,
        Bible::AnimationSlot::IDLE_CROUCHING,
        Bible::AnimationSlot::WALK_CROUCHING,
        Bible::AnimationSlot::JUMP
    };
}

bool AnimatedHumanoid::LocomotionAnimationIndices::IsValid() const {
    return layer != UINT32_MAX && standingIdle != UINT32_MAX && standingMoving != UINT32_MAX && crouchingIdle != UINT32_MAX && crouchingMoving != UINT32_MAX;
}

bool AnimatedHumanoid::Init(uint64_t parentObjectId, Bible::SkinnedModelPreset bodySkinnedModelPreset, const glm::vec3& position, const glm::vec3& rotation, float scale) {
    CleanUp();

    if (!Bible::GetHumanoidInfo(bodySkinnedModelPreset)) return false;

    m_bodySkinnedModelPreset = bodySkinnedModelPreset;
    m_animatorInstanceId = Animator::CreateAnimatorInstance();
    m_bodySkinnedGameObjectId = World::CreateSkinnedGameObject();
    m_weaponSkinnedGameObjectId = World::CreateSkinnedGameObject();

    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    SkinnedGameObject* weaponSkinnedGameObject = GetWeaponSkinnedGameObject();
    if (!animatorInstance || !bodySkinnedGameObject || !weaponSkinnedGameObject) {
        CleanUp();
        return false;
    }

    bodySkinnedGameObject->SetOwnerObjectId(parentObjectId);
    weaponSkinnedGameObject->SetOwnerObjectId(parentObjectId);
    SetPosition(position);
    SetRotation(rotation);
    SetScale(scale);

    Bible::ConfigureSkinnedModel(*bodySkinnedGameObject, bodySkinnedModelPreset);
    SkinnedModel* bodySkinnedModel = bodySkinnedGameObject->GetSkinnedModel();
    if (!bodySkinnedModel) {
        CleanUp();
        return false;
    }
    bodySkinnedGameObject->SetAnimatorInstanceId(m_animatorInstanceId);
    weaponSkinnedGameObject->SetAnimatorInstanceId(m_animatorInstanceId);
    bodySkinnedGameObject->SetAnimationModeToAnimated();
    weaponSkinnedGameObject->SetAnimationModeToAnimated();
    animatorInstance->RegisterSkinnedModels({ bodySkinnedModel->GetName() });

    return true;
}

void AnimatedHumanoid::DebugDraw() {
    if (m_debugDraw) {
        AnimatorInstance* animatorInstance = GetAnimatorInstance();
        SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
        if (animatorInstance && bodySkinnedGameObject) {
            const std::vector<SkeletonNode>& nodes = animatorInstance->GetSkeleton().GetNodes();
            const std::vector<glm::mat4>& globalPose = animatorInstance->GetGlobalPose();

            if (nodes.size() == globalPose.size()) {
                const glm::mat4 modelMatrix = bodySkinnedGameObject->GetModelMatrix();
                for (uint32_t i = 0; i < nodes.size(); i++) {
                    const glm::vec3 position = modelMatrix * globalPose[i] * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
                    DebugDraw::DrawPoint(position, YELLOW);

                    const int32_t parentIndex = nodes[i].parentIndex;
                    if (parentIndex == -1) continue;

                    const glm::vec3 parentPosition = modelMatrix * globalPose[parentIndex] * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
                    DebugDraw::DrawLine(position, parentPosition, WHITE);
                }
            }
        }
    }

    if (m_debugDrawEjectionPort) {
        SkinnedGameObject* weapon = m_equippedWeapon == m_riggedWeapon ? GetWeaponSkinnedGameObject() : GetHandAttachedWeapon();
        if (weapon && weapon->RenderingEnabled() && weapon->GetNodeIndex("EjectionPort") >= 0) {
            DebugDraw::DrawPoint(weapon->GetNodeWorldPosition("EjectionPort"), RED);
        }
    }
}

void AnimatedHumanoid::CleanUp() {
    DisableWeaponRendering();
    if (m_bodySkinnedGameObjectId != 0) World::RemoveObjectById(m_bodySkinnedGameObjectId);
    if (m_weaponSkinnedGameObjectId != 0) World::RemoveObjectById(m_weaponSkinnedGameObjectId);
    if (m_handAttachedWeaponId != 0) World::RemoveObjectById(m_handAttachedWeaponId);
    if (m_animatorInstanceId != 0) Animator::RemoveAnimatorInstance(m_animatorInstanceId);

    m_bodySkinnedModelPreset = Bible::SkinnedModelPreset::UNDEFINED;
    m_riggedWeapon = Bible::Weapon::UNDEFINED;
    m_equippedWeapon = Bible::Weapon::UNDEFINED;
    m_animationProfile = Bible::AnimationProfile::UNDEFINED;
    m_bodySkinnedGameObjectId = 0;
    m_weaponSkinnedGameObjectId = 0;
    m_handAttachedWeaponId = 0;
    m_handAttachedWeapon = Bible::Weapon::UNDEFINED;
    m_supportWristAtPump.reset();
    m_ignoredViewportIndex = -1;
    m_weaponRenderingEnabled = true;
    m_animatorInstanceId = 0;
    m_lowerBodyLocomotionAnimationIndices = {};
    m_chestLocomotionAnimationIndices = {};
    m_jumpAnimationLayerIndex = UINT32_MAX;
    m_upperBodyAnimationLayerIndex = UINT32_MAX;
    m_crouchBlend = 0.0f;
    m_movementBlend = 1.0f;
    m_jumpBlend = 0.0f;
    m_weaponAnimationSlot = Bible::AnimationSlot::UNDEFINED;
}

void AnimatedHumanoid::CreateRagdoll(const std::string& ragdollName) {
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    if (bodySkinnedGameObject) bodySkinnedGameObject->CreateRagdoll(ragdollName);
}

void AnimatedHumanoid::SetPosition(const glm::vec3& position) {
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    SkinnedGameObject* weaponSkinnedGameObject = GetWeaponSkinnedGameObject();
    if (bodySkinnedGameObject) bodySkinnedGameObject->SetPosition(position);
    if (weaponSkinnedGameObject) weaponSkinnedGameObject->SetPosition(position);
}

void AnimatedHumanoid::SetRotation(const glm::vec3& rotation) {
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    SkinnedGameObject* weaponSkinnedGameObject = GetWeaponSkinnedGameObject();
    if (bodySkinnedGameObject) {
        bodySkinnedGameObject->SetRotationX(rotation.x);
        bodySkinnedGameObject->SetRotationY(rotation.y);
        bodySkinnedGameObject->SetRotationZ(rotation.z);
    }
    if (weaponSkinnedGameObject) {
        weaponSkinnedGameObject->SetRotationX(rotation.x);
        weaponSkinnedGameObject->SetRotationY(rotation.y);
        weaponSkinnedGameObject->SetRotationZ(rotation.z);
    }
}

void AnimatedHumanoid::SetScale(float scale) {
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    SkinnedGameObject* weaponSkinnedGameObject = GetWeaponSkinnedGameObject();
    if (bodySkinnedGameObject) bodySkinnedGameObject->SetScale(scale);
    if (weaponSkinnedGameObject) weaponSkinnedGameObject->SetScale(scale);
}

void AnimatedHumanoid::SetCrouchBlend(float crouchBlend) {
    m_crouchBlend = std::clamp(crouchBlend, 0.0f, 1.0f);
    UpdateLocomotionAnimationWeights();
}

void AnimatedHumanoid::SetMovementBlend(float movementBlend) {
    m_movementBlend = std::clamp(movementBlend, 0.0f, 1.0f);
    UpdateLocomotionAnimationWeights();
}

void AnimatedHumanoid::SetJumpBlend(float jumpBlend) {
    m_jumpBlend = std::clamp(jumpBlend, 0.0f, 1.0f);
    UpdateJumpAnimationWeights();
}

void AnimatedHumanoid::SetWeapon(Bible::Weapon weapon) {
    if (weapon == m_equippedWeapon) return;

    // Hide the previous caster before changing models so its old shadow bounds are dirtied.
    m_equippedWeapon = Bible::Weapon::UNDEFINED;
    UpdateWeaponVisibility();

    const WeaponInfo* weaponInfo = weapon == Bible::Weapon::UNDEFINED ? nullptr : Bible::GetWeaponInfo(weapon);
    const Bible::Weapon previousRig = m_riggedWeapon;
    if (weaponInfo) {
        const bool equipped = weaponInfo->characterSkinnedModelPreset != Bible::SkinnedModelPreset::UNDEFINED
            ? SetRiggedWeapon(*weaponInfo)
            : weaponInfo->handAttachedWeaponNode && SetHandAttachedWeapon(*weaponInfo);
        if (equipped) m_equippedWeapon = weapon;
    }

    // The last valid rig still supplies locomotion and an idle pose for attached weapons.
    m_weaponAnimationSlot = Bible::AnimationSlot::IDLE;
    UpdateWeaponAnimation();
    if (m_riggedWeapon != previousRig) GetAnimatorInstance()->RestartAnimation();
    UpdateWeaponAttachment();
    UpdateWeaponVisibility();
}

bool AnimatedHumanoid::SetRiggedWeapon(const WeaponInfo& weaponInfo) {
    const Bible::Weapon weapon = weaponInfo.weapon;
    if (weapon == m_riggedWeapon) return true;

    const Bible::AnimationProfile animationProfile = Bible::GetHumanoidAnimationProfile(m_bodySkinnedModelPreset, weapon);
    if (animationProfile == Bible::AnimationProfile::UNDEFINED) {
        Logging::Error() << "AnimatedHumanoid::SetWeapon(..) body and weapon combination has no animation profile\n";
        return false;
    }

    for (Bible::AnimationSlot animationSlot : REQUIRED_LOCOMOTION_ANIMATION_SLOTS) {
        if (!Bible::HasAnimation(animationProfile, animationSlot)) {
            Logging::Error() << "AnimatedHumanoid::SetWeapon(..) animation profile '" << Hell::Enum::ToString(animationProfile) << "' is missing required slot '" << Hell::Enum::ToString(animationSlot) << "'\n";
            return false;
        }
        if (m_animationProfile != Bible::AnimationProfile::UNDEFINED && Bible::GetAnimation(m_animationProfile, animationSlot) != Bible::GetAnimation(animationProfile, animationSlot)) {
            Logging::Error() << "AnimatedHumanoid::SetWeapon(..) animation profile '" << Hell::Enum::ToString(animationProfile) << "' has incompatible locomotion animation '" << Hell::Enum::ToString(animationSlot) << "'\n";
            return false;
        }
    }

    const Bible::HumanoidInfo* humanoidInfo = Bible::GetHumanoidInfo(m_bodySkinnedModelPreset);
    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    SkinnedGameObject* weaponSkinnedGameObject = GetWeaponSkinnedGameObject();
    SkinnedModel* bodySkinnedModel = bodySkinnedGameObject ? bodySkinnedGameObject->GetSkinnedModel() : nullptr;
    if (!humanoidInfo || !animatorInstance || !bodySkinnedModel || !weaponSkinnedGameObject) {
        Logging::Error() << "AnimatedHumanoid::SetWeapon(..) humanoid is not initialized\n";
        return false;
    }

    const bool firstWeapon = m_riggedWeapon == Bible::Weapon::UNDEFINED;
    SkinnedModel* oldWeaponSkinnedModel = weaponSkinnedGameObject->GetSkinnedModel();
    if (!firstWeapon && !oldWeaponSkinnedModel) return false;

    const std::string oldWeaponSkinnedModelName = oldWeaponSkinnedModel ? oldWeaponSkinnedModel->GetName() : UNDEFINED_STRING;
    if (!Bible::ConfigureSkinnedModel(*weaponSkinnedGameObject, weaponInfo.characterSkinnedModelPreset)) return false;

    SkinnedModel* weaponSkinnedModel = weaponSkinnedGameObject->GetSkinnedModel();
    if (!weaponSkinnedModel) return false;

    const std::string& bodySkinnedModelName = bodySkinnedModel->GetName();
    const std::string& weaponSkinnedModelName = weaponSkinnedModel->GetName();

    if (firstWeapon) {
        animatorInstance->RegisterSkinnedModels({ bodySkinnedModelName, weaponSkinnedModelName });
        if (!ConfigureAnimator(*humanoidInfo, animationProfile, weaponSkinnedModelName)) {
            Logging::Error() << "AnimatedHumanoid::SetWeapon(..) failed to configure the animator\n";
            return false;
        }
    }
    else {
        animatorInstance->ReplaceSkinnedModel(oldWeaponSkinnedModelName, weaponSkinnedModelName);
    }

    m_riggedWeapon = weapon;
    m_animationProfile = animationProfile;
    UpdateLocomotionAnimationWeights();
    return true;
}

bool AnimatedHumanoid::SetHandAttachedWeapon(const WeaponInfo& weaponInfo) {
    SkinnedGameObject* weapon = GetHandAttachedWeapon();
    if (weapon && m_handAttachedWeapon == weaponInfo.weapon) return true;

    SkinnedGameObject* body = GetBodySkinnedGameObject();
    if (!body || body->GetNodeIndex(RIGHT_HAND_NODE) < 0) return false;
    if (!weapon) {
        const uint64_t ownerId = body->GetOwnerObjectId();
        m_handAttachedWeaponId = World::CreateSkinnedGameObject();
        weapon = GetHandAttachedWeapon();
        if (!weapon) return false;
        weapon->DisableRendering();
        weapon->SetOwnerObjectId(ownerId);
        weapon->SetIgnoredViewportIndex(m_ignoredViewportIndex);
    }

    m_handAttachedWeapon = Bible::Weapon::UNDEFINED;
    m_supportWristAtPump.reset();
    if (!Bible::ConfigureSkinnedModel(*weapon, weaponInfo.viewSkinnedModelPreset)) return false;
    weapon->SetAnimationModeToBindPose();
    weapon->SetBlendingModeByMeshName("ArmsMale", BlendingMode::DO_NOT_RENDER);
    if (weaponInfo.weapon == Bible::Weapon::P90) {
        weapon->SetBlendingModeByMeshName("P90_Magazine", BlendingMode::DEFAULT);
    }
    if (weaponInfo.weapon == Bible::Weapon::TOKAREV) {
        weapon->SetBlendingModeByMeshName("TokarevMag_02", BlendingMode::DO_NOT_RENDER);
    }
    if (weaponInfo.weapon == Bible::Weapon::AKS74U) {
        // Both magazines share one skinned mesh. Collapse the reload spare at
        // the installed magazine so it contributes no visible or shadow triangles.
        if (const int32_t spareBone = weapon->GetBoneIndex("Magazine2"); spareBone >= 0) {
            auto matrices = weapon->GetBoneSkinningMatrices();
            matrices[spareBone] = glm::mat4(0.0f);
            matrices[spareBone][3] = weapon->GetNodeModelSpaceMatrix("Magazine")[3];
            weapon->SetBindPoseSkinningMatrices(std::move(matrices));
        }
    }
    if (weaponInfo.type == WeaponType::SHOTGUN) {
        weapon->SetBlendingModeByMeshName("Shells", BlendingMode::DO_NOT_RENDER);
        if (weaponInfo.weapon == Bible::Weapon::SPAS) {
            weapon->SetBlendingModeByMeshName("Shells.002", BlendingMode::DO_NOT_RENDER);
        }
    }

    const std::string& idleClip = Bible::GetAnimation(weaponInfo.viewWeaponAnimationProfile, Bible::AnimationSlot::IDLE);
    SkinnedModel* model = weapon->GetSkinnedModel();
    if (!model || !Hell::ResourceManager::GetAnimationPtr(idleClip)) return false;

    AnimatorInstance referencePose;
    referencePose.RegisterSkinnedModels({model->GetName()});
    const Skeleton& skeleton = referencePose.GetSkeleton();
    const int32_t handIndex = skeleton.GetNodeIndex(RIGHT_HAND_NODE);
    const int32_t cameraIndex = skeleton.GetNodeIndex("camera");
    const int32_t weaponIndex = skeleton.GetNodeIndex(weaponInfo.handAttachedWeaponNode);
    if (handIndex < 0 || cameraIndex < 0 || weaponIndex < 0) {
        Logging::Error() << "AnimatedHumanoid could not find attachment nodes for '" << model->GetName() << "'\n";
        return false;
    }

    const uint32_t layer = referencePose.CreateAnimationLayer();
    referencePose.PlayAnimation(layer, idleClip, 1.0f);
    referencePose.Update(0.0f);
    const auto& pose = referencePose.GetGlobalPose();
    if (weaponInfo.weapon == Bible::Weapon::REMINGTON_870) {
        const int32_t supportIndex = skeleton.GetNodeIndex(LEFT_HAND_NODE);
        const int32_t pumpIndex = skeleton.GetNodeIndex(SHOTGUN_PUMP_NODE);
        if (supportIndex >= 0 && pumpIndex >= 0) {
            m_supportWristAtPump = glm::inverse(pose[pumpIndex]) * pose[supportIndex][3];
        }
    }
    const glm::mat4 idleFromModel = pose[weaponIndex] *
                                    glm::inverse(weapon->GetNodeModelSpaceMatrix(weaponInfo.handAttachedWeaponNode));
    const glm::vec4 wristInModel = glm::inverse(idleFromModel) * pose[handIndex][3];

    // The camera looks down -Z while the world character faces +Z. Keep the
    // authored idle orientation in that frame and use the animated wrist for position.
    const glm::mat4 bodyFromCamera(-1.0f, 0.0f, 0.0f, 0.0f,
                                  0.0f, 1.0f, 0.0f, 0.0f,
                                  0.0f, 0.0f, -1.0f, 0.0f,
                                  0.0f, 0.0f, 0.0f, 1.0f);
    m_weaponModelAtWrist = bodyFromCamera * glm::inverse(pose[cameraIndex]) * idleFromModel;
    for (int axis = 0; axis < 3; ++axis) {
        m_weaponModelAtWrist[axis] = glm::vec4(glm::normalize(glm::vec3(m_weaponModelAtWrist[axis])), 0.0f);
    }
    m_weaponModelAtWrist[3] = glm::vec4(-glm::mat3(m_weaponModelAtWrist) * glm::vec3(wristInModel), 1.0f);
    m_handAttachedWeapon = weaponInfo.weapon;
    return true;
}

void AnimatedHumanoid::UpdateWeaponAttachment(SkinnedGameObject* viewWeapon, float pumpPoseWeight) {
    if (m_equippedWeapon == Bible::Weapon::UNDEFINED || m_equippedWeapon != m_handAttachedWeapon || !m_weaponRenderingEnabled) return;

    SkinnedGameObject* body = GetBodySkinnedGameObject();
    SkinnedGameObject* weapon = GetHandAttachedWeapon();
    if (!body || !weapon) return;

    glm::mat4 worldFromWrist = body->GetModelMatrix();
    worldFromWrist[3] = body->GetNodeWorldMatrix(RIGHT_HAND_NODE)[3];
    weapon->SetAnimationModeToBindPose();
    weapon->SetModelMatrixOverride(worldFromWrist * m_weaponModelAtWrist);

    const WeaponInfo* info = Bible::GetWeaponInfo(m_handAttachedWeapon);
    const SkinnedModel* model = weapon->GetSkinnedModel();
    if (!info || !info->animateHandAttachedWeapon || !viewWeapon || !model || viewWeapon->GetSkinnedModel() != model) return;

    const uint64_t viewAnimatorId = viewWeapon->GetAnimatorInstanceId();
    AnimatorInstance* viewAnimator = Animator::GetAnimatorInstanceByObjectId(viewAnimatorId);
    if (!viewAnimator) return;

    const int32_t bindIndex = weapon->GetNodeIndex(info->handAttachedWeaponNode);
    const int32_t poseIndex = viewAnimator->GetSkeleton().GetNodeIndex(info->handAttachedWeaponNode);
    const auto& bindPose = model->GetGlobalBindPoseMatrices();
    const auto& animatedPose = viewAnimator->GetGlobalPose();
    if (bindIndex < 0 || static_cast<size_t>(bindIndex) >= bindPose.size() ||
        poseIndex < 0 || static_cast<size_t>(poseIndex) >= animatedPose.size()) return;

    const glm::mat4& animatedReceiver = animatedPose[poseIndex];
    const float determinant = glm::determinant(glm::mat3(animatedReceiver));
    if (!std::isfinite(determinant) || determinant == 0.0f) return;

    const bool usePumpPose = pumpPoseWeight > 0.0f && m_supportWristAtPump &&
        m_bodySkinnedModelPreset == Bible::SkinnedModelPreset::RAT_KING;
    AnimatorInstance* bodyAnimator = usePumpPose ? GetAnimatorInstance() : nullptr;
    if (bodyAnimator) {
        // Bring the long shotgun back toward the torso for the pump action.
        constexpr glm::vec3 PUMP_BRACE_OFFSET(0.04f, -0.10f, -0.31f);
        const glm::vec3 wrist = body->GetNodeModelSpaceMatrix(RIGHT_HAND_NODE)[3];
        bodyAnimator->ApplyTwoBoneReach(RIGHT_HAND_NODE, wrist + PUMP_BRACE_OFFSET * pumpPoseWeight);
        worldFromWrist[3] = body->GetNodeWorldMatrix(RIGHT_HAND_NODE)[3];
    }

    // Pin the receiver to the world grip and keep the movement of parts relative to it.
    weapon->SetAnimatorInstanceId(viewAnimatorId);
    weapon->SetAnimationModeToAnimated();
    weapon->SetModelMatrixOverride(worldFromWrist * m_weaponModelAtWrist * bindPose[bindIndex] * glm::inverse(animatedReceiver));

    if (bodyAnimator) {
        const glm::mat4 bodyFromPump = glm::inverse(body->GetModelMatrix()) * weapon->GetNodeWorldMatrix(SHOTGUN_PUMP_NODE);
        const glm::vec3 pumpGrip = bodyFromPump * m_supportWristAtPump.value();
        const glm::vec3 wrist = body->GetNodeModelSpaceMatrix(LEFT_HAND_NODE)[3];
        bodyAnimator->ApplyTwoBoneReach(LEFT_HAND_NODE, glm::mix(wrist, pumpGrip, pumpPoseWeight));
    }
}

SkinnedGameObject* AnimatedHumanoid::GetHandAttachedWeapon() {
    return World::GetSkinnedGameObjectByObjectId(m_handAttachedWeaponId);
}

void AnimatedHumanoid::SetWeaponAnimation(Bible::AnimationSlot animationSlot) {
    if (m_weaponAnimationSlot == animationSlot) return;
    if (animationSlot != Bible::AnimationSlot::UNDEFINED && !Bible::HasAnimation(m_animationProfile, animationSlot)) {
        Logging::Error() << "AnimatedHumanoid::SetWeaponAnimation(..) animation profile '" << Hell::Enum::ToString(m_animationProfile) << "' is missing slot '" << Hell::Enum::ToString(animationSlot) << "'\n";
        return;
    }
    m_weaponAnimationSlot = animationSlot;
    UpdateWeaponAnimation();
}

void AnimatedHumanoid::SetDebugDraw(bool debugDraw) {
    m_debugDraw = debugDraw;
}

void AnimatedHumanoid::SetDebugDrawEjectionPort(bool debugDrawEjectionPort) {
    m_debugDrawEjectionPort = debugDrawEjectionPort;
}

void AnimatedHumanoid::SetIgnoredViewportIndex(int32_t viewportIndex) {
    m_ignoredViewportIndex = viewportIndex;
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    SkinnedGameObject* weaponSkinnedGameObject = GetWeaponSkinnedGameObject();
    if (bodySkinnedGameObject) bodySkinnedGameObject->SetIgnoredViewportIndex(viewportIndex);
    if (weaponSkinnedGameObject) weaponSkinnedGameObject->SetIgnoredViewportIndex(viewportIndex);
    if (SkinnedGameObject* weapon = GetHandAttachedWeapon()) weapon->SetIgnoredViewportIndex(viewportIndex);
}

void AnimatedHumanoid::SetBodyAnimationModeToAnimated() {
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    if (!bodySkinnedGameObject) return;

    if (Ragdoll* ragdoll = bodySkinnedGameObject->GetRagdoll()) ragdoll->DisableSimulation();
    bodySkinnedGameObject->SetAnimationModeToAnimated();
}

void AnimatedHumanoid::SetBodyAnimationModeToRagdoll() {
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    if (bodySkinnedGameObject) bodySkinnedGameObject->SetAnimationModeToRagdoll();
}

void AnimatedHumanoid::EnableWeaponRendering() {
    m_weaponRenderingEnabled = true;
    UpdateWeaponAttachment();
    UpdateWeaponVisibility();
}

void AnimatedHumanoid::DisableWeaponRendering() {
    m_weaponRenderingEnabled = false;
    UpdateWeaponVisibility();
}

void AnimatedHumanoid::UpdateWeaponVisibility() {
    if (SkinnedGameObject* weapon = GetWeaponSkinnedGameObject()) {
        if (m_weaponRenderingEnabled && m_equippedWeapon != Bible::Weapon::UNDEFINED && m_equippedWeapon == m_riggedWeapon) {
            weapon->EnableRendering();
        }
        else {
            weapon->DisableRendering();
        }
    }
    if (SkinnedGameObject* weapon = GetHandAttachedWeapon()) {
        if (m_weaponRenderingEnabled && m_equippedWeapon != Bible::Weapon::UNDEFINED && m_equippedWeapon == m_handAttachedWeapon) {
            weapon->EnableRendering();
        }
        else {
            weapon->DisableRendering();
            weapon->SetAnimationModeToBindPose();
        }
    }
}

void AnimatedHumanoid::PlayJumpAnimation() {
    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    if (!animatorInstance || m_jumpAnimationLayerIndex == UINT32_MAX) return;
    if (!Bible::HasAnimation(m_animationProfile, Bible::AnimationSlot::JUMP)) {
        Logging::Error() << "AnimatedHumanoid::PlayJumpAnimation() animation profile '" << Hell::Enum::ToString(m_animationProfile) << "' is missing the jump animation\n";
        return;
    }

    animatorInstance->PlayAnimation(m_jumpAnimationLayerIndex, Bible::GetAnimation(m_animationProfile, Bible::AnimationSlot::JUMP), 1.0f);
}

bool AnimatedHumanoid::IsJumpAnimationComplete() {
    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    if (!animatorInstance || m_jumpAnimationLayerIndex == UINT32_MAX) return true;
    return animatorInstance->IsAnimationComplete(m_jumpAnimationLayerIndex);
}

void AnimatedHumanoid::PlayCharacterWeaponAnimation(Bible::AnimationSlot animationSlot) {
    if (m_equippedWeapon != m_riggedWeapon) return;
    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    if (!animatorInstance || m_upperBodyAnimationLayerIndex == UINT32_MAX) return;
    if (!Bible::HasAnimation(m_animationProfile, animationSlot)) {
        Logging::Error() << "AnimatedHumanoid::PlayCharacterWeaponAnimation(..) animation profile '" << Hell::Enum::ToString(m_animationProfile) << "' is missing slot '" << Hell::Enum::ToString(animationSlot) << "'\n";
        return;
    }

    animatorInstance->SetAnimationLayerWeight(m_upperBodyAnimationLayerIndex, 1.0f);
    animatorInstance->PlayAnimation(m_upperBodyAnimationLayerIndex, Bible::GetAnimation(m_animationProfile, animationSlot), 1.0f);
}

void AnimatedHumanoid::PlayAndLoopCharacterWeaponAnimation(Bible::AnimationSlot animationSlot) {
    if (m_equippedWeapon != m_riggedWeapon) return;
    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    if (!animatorInstance || m_upperBodyAnimationLayerIndex == UINT32_MAX) return;
    if (!Bible::HasAnimation(m_animationProfile, animationSlot)) {
        Logging::Error() << "AnimatedHumanoid::PlayAndLoopCharacterWeaponAnimation(..) animation profile '" << Hell::Enum::ToString(m_animationProfile) << "' is missing slot '" << Hell::Enum::ToString(animationSlot) << "'\n";
        return;
    }

    animatorInstance->SetAnimationLayerWeight(m_upperBodyAnimationLayerIndex, 1.0f);
    animatorInstance->PlayAndLoopAnimation(m_upperBodyAnimationLayerIndex, Bible::GetAnimation(m_animationProfile, animationSlot), 1.0f);
}

uint64_t AnimatedHumanoid::GetRagdollId() {
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    return bodySkinnedGameObject ? bodySkinnedGameObject->GetRagdollId() : 0;
}

Ragdoll* AnimatedHumanoid::GetRagdoll() {
    SkinnedGameObject* bodySkinnedGameObject = GetBodySkinnedGameObject();
    return bodySkinnedGameObject ? bodySkinnedGameObject->GetRagdoll() : nullptr;
}

AnimatorInstance* AnimatedHumanoid::GetAnimatorInstance() {
    return Animator::GetAnimatorInstanceByObjectId(m_animatorInstanceId);
}

SkinnedGameObject* AnimatedHumanoid::GetBodySkinnedGameObject() {
    return World::GetSkinnedGameObjectByObjectId(m_bodySkinnedGameObjectId);
}

SkinnedGameObject* AnimatedHumanoid::GetWeaponSkinnedGameObject() {
    return World::GetSkinnedGameObjectByObjectId(m_weaponSkinnedGameObjectId);
}

bool AnimatedHumanoid::ConfigureAnimator(const Bible::HumanoidInfo& humanoidInfo, Bible::AnimationProfile animationProfile, const std::string& weaponSkinnedModelName) {
    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    if (!animatorInstance) return false;

    constexpr const char* weaponMotionSourceNodeName = RIGHT_HAND_NODE;
    animatorInstance->SetSkinnedModelMotionSource(weaponSkinnedModelName, weaponMotionSourceNodeName);

    const auto configureLocomotionLayer = [&](LocomotionAnimationIndices& indices, const std::vector<std::string>& boneMasks) {
        indices.layer = animatorInstance->CreateAnimationLayer();
        if (indices.layer == UINT32_MAX) return false;

        indices.standingIdle = animatorInstance->AddBlendAnimation(indices.layer, Bible::GetAnimation(animationProfile, Bible::AnimationSlot::IDLE), 1.0f);
        indices.standingMoving = animatorInstance->AddBlendAnimation(indices.layer, Bible::GetAnimation(animationProfile, Bible::AnimationSlot::WALK), 1.0f);
        indices.crouchingIdle = animatorInstance->AddBlendAnimation(indices.layer, Bible::GetAnimation(animationProfile, Bible::AnimationSlot::IDLE_CROUCHING), 1.0f);
        indices.crouchingMoving = animatorInstance->AddBlendAnimation(indices.layer, Bible::GetAnimation(animationProfile, Bible::AnimationSlot::WALK_CROUCHING), 1.0f);
        animatorInstance->SetAnimationLayerBoneMasks(indices.layer, boneMasks);
        return indices.IsValid();
    };

    if (!configureLocomotionLayer(m_lowerBodyLocomotionAnimationIndices, humanoidInfo.lowerBodyBoneMasks) ||
        !configureLocomotionLayer(m_chestLocomotionAnimationIndices, humanoidInfo.chestBoneMasks)) {
        Logging::Error() << "AnimatedHumanoid::ConfigureAnimator(..) failed to create the locomotion blends\n";
        return false;
    }

    m_jumpAnimationLayerIndex = animatorInstance->CreateAnimationLayer();
    if (m_jumpAnimationLayerIndex == UINT32_MAX) return false;
    animatorInstance->SetAnimationLayerBoneMasks(m_jumpAnimationLayerIndex, humanoidInfo.lowerBodyBoneMasks);
    animatorInstance->SetAnimationLayerWeight(m_jumpAnimationLayerIndex, 0.0f);

    m_upperBodyAnimationLayerIndex = animatorInstance->CreateAnimationLayer();
    if (m_upperBodyAnimationLayerIndex == UINT32_MAX) return false;

    animatorInstance->SetAnimationLayerSkinnedModelWeightSource(m_upperBodyAnimationLayerIndex, weaponSkinnedModelName, weaponMotionSourceNodeName);
    animatorInstance->SetAnimationLayerBoneMasks(m_upperBodyAnimationLayerIndex, humanoidInfo.upperBodyBoneMasks);
    animatorInstance->SetAnimationLayerGlobalRotationBlend(m_upperBodyAnimationLayerIndex, true);
    animatorInstance->SetMorphSourceLayer(m_upperBodyAnimationLayerIndex);
    UpdateLocomotionAnimationWeights();
    UpdateJumpAnimationWeights();
    return true;
}

void AnimatedHumanoid::UpdateLocomotionAnimationWeights() {
    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    if (!animatorInstance) return;

    const float standingWeight = 1.0f - m_crouchBlend;
    const float crouchingWeight = m_crouchBlend;
    const auto updateLayer = [&](const LocomotionAnimationIndices& indices) {
        if (!indices.IsValid()) return;
        animatorInstance->SetAnimationWeight(indices.layer, indices.standingIdle, (1.0f - m_movementBlend) * standingWeight);
        animatorInstance->SetAnimationWeight(indices.layer, indices.standingMoving, m_movementBlend * standingWeight);
        animatorInstance->SetAnimationWeight(indices.layer, indices.crouchingIdle, (1.0f - m_movementBlend) * crouchingWeight);
        animatorInstance->SetAnimationWeight(indices.layer, indices.crouchingMoving, m_movementBlend * crouchingWeight);
    };

    updateLayer(m_lowerBodyLocomotionAnimationIndices);
    updateLayer(m_chestLocomotionAnimationIndices);
}

void AnimatedHumanoid::UpdateJumpAnimationWeights() {
    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    if (!animatorInstance || !m_lowerBodyLocomotionAnimationIndices.IsValid() || !m_chestLocomotionAnimationIndices.IsValid() || m_jumpAnimationLayerIndex == UINT32_MAX) return;

    animatorInstance->SetAnimationLayerWeight(m_lowerBodyLocomotionAnimationIndices.layer, 1.0f - m_jumpBlend);
    animatorInstance->SetAnimationLayerWeight(m_chestLocomotionAnimationIndices.layer, 1.0f);
    animatorInstance->SetAnimationLayerWeight(m_jumpAnimationLayerIndex, m_jumpBlend);
}

void AnimatedHumanoid::UpdateWeaponAnimation() {
    AnimatorInstance* animatorInstance = GetAnimatorInstance();
    if (!animatorInstance || m_upperBodyAnimationLayerIndex == UINT32_MAX) return;

    const bool animationEnabled = m_weaponAnimationSlot != Bible::AnimationSlot::UNDEFINED;
    if (animationEnabled && !Bible::HasAnimation(m_animationProfile, m_weaponAnimationSlot)) return;
    animatorInstance->SetAnimationLayerWeight(m_upperBodyAnimationLayerIndex, animationEnabled ? 1.0f : 0.0f);
    if (animationEnabled) animatorInstance->PlayAndLoopAnimation(m_upperBodyAnimationLayerIndex, Bible::GetAnimation(m_animationProfile, m_weaponAnimationSlot), 1.0f);
}

}
