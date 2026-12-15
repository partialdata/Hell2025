#include "Player.h"

#include "Unloved/Render/RenderDataManager.h"

namespace Unloved {

void Player::UpdateSpriteSheets(float deltaTime) {
    // Muzzle flash
    const WeaponInfo* weaponInfo = GetCurrentWeaponInfo();
    if (ViewportIsVisible() && weaponInfo && weaponInfo->type != WeaponType::MELEE) {
        m_muzzleFlash.SetPosition(m_muzzleFlashSpawnPosition);
        m_muzzleFlash.Update(deltaTime);

        //DebugDraw::DrawPoint(boneWorldPosition, YELLOW);

        if (m_muzzleFlash.IsRenderingEnabled() && m_muzzleFlash.GetTimeAsPercentage() < 0.1325f) {
            SpriteSheetRenderItem renderItem = m_muzzleFlash.GetRenderItem();
            renderItem.exclusiveViewportIndex = m_viewportIndex;

            RenderDataManager::SubmitSpriteSheetRenderItem(renderItem);
        }
    }
}

} // namespace Unloved
