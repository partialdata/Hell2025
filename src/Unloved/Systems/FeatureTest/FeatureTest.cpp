#include "FeatureTest.h"

#include "Hell/Input.h"
#include "Hell/Physics.h"

#include "Unloved/Bible/Bible.h"
#include "Unloved/Objects/Lighting/Light.h"
#include "Unloved/Objects/Renderables/SkinnedGameObject.h"
#include "Unloved/World/World.h"

namespace Unloved::FeatureTest {

    static uint64_t trapKingSkinnedGameObjectId = 0;

    void UpdateRagdollTest();
    void UpdateRatKing();
    void UpdateTrapKing();

    void Update() {
        UpdateRagdollTest();
        // UpdateTrapKing();
    }

    void CleanUp() {
        World::RemoveObjectById(trapKingSkinnedGameObjectId);
        trapKingSkinnedGameObjectId = 0;
    }

    void UpdateRagdollTest() {
        auto& ragdolls = Hell::Physics::GetRagdolls();
        for (auto it = ragdolls.begin(); it != ragdolls.end(); ) {
            Ragdoll& ragdoll = it->second;

            // Disable ragdoll simulation  and reset to initial pose
            if (Hell::Input::KeyPressed(HELL_KEY_Y)) {
                ragdoll.SetToInitialPose();
                ragdoll.DisableSimulation();

                for (Light& light : Unloved::World::GetLights()) {
                    AABB aabb = ragdoll.GetWorldSpaceAABB();
                    if (aabb.IntersectsSphere(light.GetPosition(), light.GetRadius())) {
                        light.ForceDirty();
                    }
                }
            }

            // Enable ragdoll simulation and reset to initial pose
            if (Hell::Input::KeyPressed(HELL_KEY_O)) {
                ragdoll.EnableSimulation();

                for (Light& light : Unloved::World::GetLights()) {
                    AABB aabb = ragdoll.GetWorldSpaceAABB();
                    if (aabb.IntersectsSphere(light.GetPosition(), light.GetRadius())) {
                        light.ForceDirty();
                    }
                }
            }
            ++it;
        }
    }

    void UpdateTrapKing() {
        // Create if non-existent
        if (trapKingSkinnedGameObjectId == 0) {
            World::RemoveObjectById(trapKingSkinnedGameObjectId);

            trapKingSkinnedGameObjectId = World::CreateSkinnedGameObject();
            SkinnedGameObject* object = World::GetSkinnedGameObjectByObjectId(trapKingSkinnedGameObjectId);
            if (!object) return;

            Bible::ConfigureSkinnedModel(*object, Bible::SkinnedModelPreset::TRAP_KING);
            object->SetPosition(glm::vec3(36.0f, 31.0f, 36.23f));
            object->SetAnimationModeToBindPose();
        }
    }
}
