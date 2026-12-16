#include "Player.h"

#include "Unloved/Bible/Bible.h"

namespace Unloved {

void Player::NextWeapon() {
    if (const WeaponState* next = m_weaponEquipment.FindNextOwnedWeapon(m_inventory.GetWeaponStates())) {
        EquipWeapon(*next, WeaponAction::DRAW_BEGIN);
    }
}

bool Player::SwitchWeapon(const std::string& name, WeaponAction action) {
    const WeaponState* state = m_inventory.GetWeaponStateByName(name);
    return state && EquipWeapon(*state, action);
}

bool Player::EquipWeapon(const WeaponState& state, WeaponAction action) {
    if (!state.has || state.weapon == Bible::Weapon::UNDEFINED) return false;

    AnimatorInstance* animator = GetViewWeaponAnimatorInstance();
    SkinnedGameObject* viewWeapon = GetViewWeaponSkinnedGameObject();
    const WeaponInfo* info = Bible::GetWeaponInfo(state.weapon);
    if (!animator || !viewWeapon || !info) return false;

    const SkinnedModel* oldModel = viewWeapon->GetSkinnedModel();
    if (!Bible::ConfigureSkinnedModel(*viewWeapon, info->viewSkinnedModelPreset)) return false;

    const SkinnedModel* newModel = viewWeapon->GetSkinnedModel();
    if (!oldModel) {
        animator->RegisterSkinnedModels({newModel->GetName()});
    }
    else if (oldModel != newModel) {
        animator->ReplaceSkinnedModel(oldModel->GetName(), newModel->GetName());
    }
    if (oldModel != newModel) m_camera.ResetViewOffset();

    m_weaponEquipment.SetSelectedWeapon(state.weapon);
    m_weaponAction = action;
    viewWeapon->SetName(state.name);
    UpdateViewWeaponVisibility();
    m_animatedHumanoid.SetWeapon(state.weapon);

    if (state.weapon == Bible::Weapon::GLOCK) {
        m_redDot.Init(m_playerId, "RedDot", {});
        m_redDot.DisableMarkingStaticSceneBvhAsDirty();
        m_redDot.DisableCSMShadows();
        m_redDot.DisablePointLightShadows();

        m_supressor.Init(m_playerId, "Suppressor", {});
        m_supressor.DisableMarkingStaticSceneBvhAsDirty();
        m_supressor.DisableCSMShadows();
        m_supressor.DisablePointLightShadows();
    }
    else {
        m_redDot.CleanUp();
        m_supressor.CleanUp();
    }

    if (state.weapon == Bible::Weapon::P90) {
        Bible::ConfigureP90MagazineMeshNodes(m_playerId, &m_p90MagMeshNodes);
    }
    else {
        m_p90MagMeshNodes.CleanUp();
    }
    return true;
}

void Player::ClearWeaponSelection() {
    m_weaponEquipment.SetSelectedWeapon(Bible::Weapon::UNDEFINED);
    m_camera.ResetViewOffset();
    if (SkinnedGameObject* viewWeapon = GetViewWeaponSkinnedGameObject()) viewWeapon->DisableRendering();
    m_animatedHumanoid.SetWeapon(Bible::Weapon::UNDEFINED);
    m_redDot.CleanUp();
    m_supressor.CleanUp();
    m_p90MagMeshNodes.CleanUp();
}

WeaponInfo* Player::GetCurrentWeaponInfo() {
    const Bible::Weapon selected = m_weaponEquipment.GetSelectedWeapon();
    return selected == Bible::Weapon::UNDEFINED ? nullptr : Bible::GetWeaponInfo(selected);
}

const std::string& Player::GetSelectedWeaponName() {
    static const std::string undefined = UNDEFINED_STRING;
    const WeaponState* state = GetCurrentWeaponState();
    return state ? state->name : undefined;
}

WeaponState* Player::GetCurrentWeaponState() {
    const Bible::Weapon selected = m_weaponEquipment.GetSelectedWeapon();
    if (selected == Bible::Weapon::UNDEFINED) return nullptr;
    WeaponState* state = m_inventory.GetWeaponState(selected);
    return state && state->has ? state : nullptr;
}

}
