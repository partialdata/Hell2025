#pragma once

#include "Hell/Common/Constants.h"
#include "Unloved/Common/Constants.h"
#include "Unloved/Weapons/WeaponCommon.h"

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace Unloved {

struct InventoryItem {
    std::string m_name = UNDEFINED_STRING;
    glm::ivec2 m_gridLocation = glm::ivec2(-1, -1);
    std::vector<std::string> m_attachments;
    bool m_rotatedInGrid = false;
};

struct Inventory {
    Inventory();
    void Init();
    bool AddInventoryItem(const std::string& name);
    bool CanFitItem(int cellSize) const;
    void RemoveItemByIndex(int index);
    bool HasItem(const std::string& itemName) const;
    void GiveAmmo(Bible::Ammo ammo, int amount);
    void GiveWeapon(const std::string& name);

    AmmoState* GetAmmoState(Bible::Ammo ammo);
    WeaponState* GetWeaponState(Bible::Weapon weapon);
    WeaponState* GetWeaponStateByName(const std::string& name);
    const std::vector<WeaponState>& GetWeaponStates() const { return m_weaponStates; }

    int GetGridCountX() const { return m_gridCountX; }
    int GetGridCountY() const { return m_gridCountY; }
    int GetItemIndexAtCell(int x, int y) const;
    const std::vector<InventoryItem>& GetItems() const { return m_items; }

private:
    void ClearInventory();
    glm::ivec2 GetNextFreeLocation(int itemCellSize) const;
    void UpdateOccupiedSlotsArray();
    bool InBounds(int x, int y) const;

    int m_itemIndex2DArray[MAX_INVENTORY_X_SIZE][MAX_INVENTORY_Y_SIZE];
    int m_gridCountX = 4;
    int m_gridCountY = 4;
    std::vector<InventoryItem> m_items;
    std::vector<WeaponState> m_weaponStates;
    std::vector<AmmoState> m_ammoStates;
};

}
