#pragma once

#include "Unloved/Weapons/WeaponCommon.h"

#include <algorithm>
#include <span>

namespace Unloved {

class WeaponEquipment {
public:
    Bible::Weapon GetSelectedWeapon() const { return m_selectedWeapon; }
    void SetSelectedWeapon(Bible::Weapon weapon) { m_selectedWeapon = weapon; }

    const WeaponState* FindNextOwnedWeapon(std::span<const WeaponState> weapons) const {
        const auto current = std::ranges::find(weapons, m_selectedWeapon, &WeaponState::weapon);
        const auto start = current == weapons.end() ? weapons.begin() : current + 1;
        const auto isOwned = [](const WeaponState& state) {
            return state.has && state.weapon != Bible::Weapon::UNDEFINED;
        };
        const auto next = std::find_if(start, weapons.end(), isOwned);
        if (next != weapons.end()) return &*next;

        const auto wrapped = std::find_if(weapons.begin(), start, isOwned);
        return wrapped == start ? nullptr : &*wrapped;
    }

private:
    Bible::Weapon m_selectedWeapon = Bible::Weapon::UNDEFINED;
};

}
