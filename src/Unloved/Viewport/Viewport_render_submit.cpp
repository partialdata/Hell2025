#include "ViewportManager.h"

#include "Unloved/EditorSession/Core/EditorViewports.h"
#include "Unloved/EditorSession/EditorSession.h"
#include "Unloved/EditorSession/Gizmo/Gizmo.h"
#include "Unloved/EditorSession/HeightMap/EditorHeightMap.h"
#include "Unloved/Objects/Props/PickUp.h"
#include "Unloved/Render/RenderDataManager.h"
#include "Unloved/Render/RenderView.h"
#include "Unloved/Session/Session.h"
#include "Unloved/Systems/Mirrors/MirrorManager.h"
#include "Unloved/World/World.h"

#include <utility>

namespace Unloved::ViewportManager {

void SubmitRenderViews() {
    const bool editorActive = EditorSession::IsActive();
    if (editorActive) {
        RenderDataManager::SubmitEditorRenderMode(EditorSession::GetRenderMode());
        if (EditorSession::IsHeightMapEditorActive()) {
            EditorSession::HeightMapEditor::SubmitRenderData();
        }
    }
    for (Viewport& viewport : GetViewports()) {
        if (!viewport.IsVisible()) continue;

        const uint32_t index = viewport.GetViewportIndex();
        RenderView view;
        view.projection = viewport.GetProjectionMatrix();
        view.projectionReverseZ = viewport.GetProjectionMatrixReverseZ();
        view.skyboxProjection = viewport.GetPerpsectiveMatrix();
        view.position = viewport.GetPosition();
        view.size = viewport.GetSize();

        Player* player = Session::GetLocalPlayerByViewportIndex(index);
        if (player) {
            view.glassSortPosition = player->GetCameraPosition();
            view.blurInventoryBackground = !editorActive && player->InventoryIsOpen();
            if (player->GetInventoryState() == InventoryState::EXAMINE_ITEM) {
                view.inventoryExamineItems = player->GetInventoryExamineRenderItems();
            }
            if (player->InteractFound()) {
                auto* pickup = World::GetPickUpByObjectId(player->GetInteractObjectId());
                if (pickup && !pickup->IsDespawned()) {
                    view.pickupHighlightItems = pickup->GetRenderItems();
                }
            }
        }

        if (editorActive) {
            view.view = EditorSession::Viewports::GetViewMatrix(index);
            view.isOrtho = viewport.IsOrthographic();
            view.orthoSize = viewport.GetOrthoSize();
            view.fov = viewport.GetPerspectiveFOV();
            Gizmo::SubmitRenderItems(index, view);
        }
        else if (player) {
            view.view = player->IsDead()
                ? player->m_deathCamViewMatrix
                : Session::GetLocalPlayerCameraByViewportIndex(index)->GetViewMatrix();
            view.fov = player->GetFov();
            view.isInShop = player->IsInShop();
            view.colorTint = glm::vec4(player->GetViewportColorTint(), 1.0f);
            view.colorContrast = player->GetViewportContrast();
            view.vignetteColor = glm::vec4(player->GetVignetteColor(), 0.0f);
            view.vignetteIntensity = player->GetVignettIntensityScalar();
            view.flashlightProjectionView = player->GetFlashlightProjectionView();
            view.flashlightDirection = glm::vec4(player->GetFlashlightDirection(), 0.0f);
            view.flashlightPosition = glm::vec4(player->GetFlashlightPosition(), 0.0f);
            view.flashlightModifier = player->GetFlashLightModifer();
        }

        view.frustum.Update(view.projection * view.view);
        // DDGI and grass also read the viewport frustum outside draw preparation.
        viewport.GetFrustum() = view.frustum;

        if (Mirror* mirror = MirrorManager::GetMirrorByObjectId(viewport.GetMirrorId())) {
            if (const Frustum* frustum = mirror->GetFrustum(index)) {
                view.mirrorFrustum = *frustum;
            }
        }
        RenderDataManager::SubmitView(index, std::move(view));
    }
}

}
