#include "Inventory.h"

#include "Hell/Common/Enum.h"
#include "Hell/Logging.h"

#include "Unloved/Bible/Bible.h"

#include <iostream> // TODO: cleanup logging
#include <utility>

namespace Unloved {

Inventory::Inventory() {
    UpdateOccupiedSlotsArray();
}

void Inventory::Init() {
    ClearInventory();
}

bool Inventory::AddInventoryItem(const std::string& name) {
    Bible::ItemInfo* itemInfo = Bible::GetItemInfoByName(name);
    if (!itemInfo) return false;

    // Find the next free location
    glm::ivec2 nextFreeLocation = GetNextFreeLocation(itemInfo->m_inventoryInfo.cellSize);

    // Oh there wasn't one?
    if (nextFreeLocation == glm::ivec2(-1, -1)) {
        std::cout << "NO FREE SPACE FOR ITEM '" << name << "'\n";
        return false;
    }

    // Yay, there was, insert it!
    InventoryItem item;
    item.m_name = name;
    item.m_gridLocation = nextFreeLocation;
    m_items.push_back(item);

    UpdateOccupiedSlotsArray();
    return true;
}

bool Inventory::CanFitItem(int cellSize) const {
    return cellSize > 0 && GetNextFreeLocation(cellSize) != glm::ivec2(-1);
}

void Inventory::ClearInventory() {
    m_items.clear();
    m_weaponStates.clear();
    m_ammoStates.clear();

    // Reset weapon states
    for (const std::string& name : Bible::GetWeaponNameList()) {
        WeaponState& state = m_weaponStates.emplace_back();
        state.name = name;
        if (const WeaponInfo* info = Bible::GetWeaponInfoByName(name)) state.weapon = info->weapon;
        state.has = false;
        state.ammoInMag = 0;
    }

    // Reset ammo states
    for (int i = 1; i < Hell::Enum::GetCount<Bible::Ammo>(); ++i) {
        AmmoState& state = m_ammoStates.emplace_back();
        state.ammo = Hell::Enum::FromInt<Bible::Ammo>(i);
        state.ammoOnHand = 0;
    }

    UpdateOccupiedSlotsArray();
}

bool Inventory::HasItem(const std::string& itemName) const {
    for (const InventoryItem& item : m_items) {
        if (item.m_name == itemName) {
            return true;
        }
    }
    return false;
}

void Inventory::RemoveItemByIndex(int index) {
    if (index >= 0 && index < m_items.size()) {
        m_items.erase(m_items.begin() + index);
		UpdateOccupiedSlotsArray();
    }
    else {
        Logging::Error() << "Inventory::RemoveItemByIndex(..) failed to remove item with index '" << index << "' from m_items of size '" << m_items.size() << "'\n";
    }
}

void Inventory::UpdateOccupiedSlotsArray() {
    // Initialize to empty
    for (int x = 0; x < MAX_INVENTORY_X_SIZE; x++)
        for (int y = 0; y < MAX_INVENTORY_Y_SIZE; y++)
            m_itemIndex2DArray[x][y] = -1;

    // Mark occupied cells
    for (int i = 0; i < (int)m_items.size(); i++) {
        InventoryItem& item = m_items[i];
        Bible::ItemInfo* itemInfo = Bible::GetItemInfoByName(item.m_name);
        if (!itemInfo) continue;

        int w = itemInfo->GetCellSize(); // horizontal width by default
        int h = 1;
        int originX = item.m_gridLocation.x;
        int originY = item.m_gridLocation.y;

        if (item.m_rotatedInGrid) {
            // vertical footprint; anchor is BOTTOM cell
            std::swap(w, h);                              // w=1, h=size
            originY -= (itemInfo->GetCellSize()  - 1);    // move origin to the TOP cell
        }

        for (int dx = 0; dx < w; ++dx) {
            for (int dy = 0; dy < h; ++dy) {
                int x = originX + dx;
                int y = originY + dy;
                if (InBounds(x, y)) {
                    m_itemIndex2DArray[x][y] = i;
                }
            }
        }
    }
}

int Inventory::GetItemIndexAtCell(int x, int y) const {
    return InBounds(x, y) ? m_itemIndex2DArray[x][y] : -1;
}

glm::ivec2 Inventory::GetNextFreeLocation(int itemCellSize) const {
    if (itemCellSize <= 0) return glm::ivec2(-1);

    for (int y = 0; y < m_gridCountY; ++y) {
        for (int x = 0; x <= m_gridCountX - itemCellSize; ++x) {
            int width = 0;
            while (width < itemCellSize && GetItemIndexAtCell(x + width, y) == -1) ++width;
            if (width == itemCellSize) return {x, y};
        }
    }
    return glm::ivec2(-1);
}

bool Inventory::InBounds(int x, int y) const {
    return x >= 0 && y >= 0 && x < m_gridCountX && y < m_gridCountY;
}

void Inventory::GiveAmmo(Bible::Ammo ammo, int amount) {
    if (amount == 0) {
        Logging::Warning() << "Inventory::GiveAmmo(..) tried to give 0 '" << Hell::Enum::ToString(ammo) << "' ammo";
        return;
    }

    for (AmmoState& ammoState : m_ammoStates) {
        if (ammoState.ammo == ammo) {
            ammoState.ammoOnHand += amount;
            return;
        }
    }

    Logging::Warning() << "Inventory::GiveAmmo(..) failed: '" << Hell::Enum::ToString(ammo) << "' not found in m_ammoStates";
}


//void Inventory::GiveItem(const std::string& name) {
//
//}

void Inventory::GiveWeapon(const std::string& name) {
    for (WeaponState& weaponState : m_weaponStates) {
        if (weaponState.name == name) {

            // If you don't already have it
            if (!weaponState.has) {
                weaponState.has = true;
                weaponState.ammoInMag = Bible::GetWeaponMagSize(name);
                AddInventoryItem(name);
            }
            // If you do already have it
            else {
                if (const WeaponInfo* weaponInfo = Bible::GetWeaponInfoByName(name); weaponInfo && weaponInfo->ammo != Bible::Ammo::UNDEFINED) {
                    const int magazineSize = Bible::GetWeaponMagSize(name);
                    if (magazineSize > 0) GiveAmmo(weaponInfo->ammo, magazineSize);
                }
            }
            return;
        }
    }

    Logging::Warning() << "Inventory::GiveWeapon(..) failed: '" << name << "' not found in g_weaponStates";
}

WeaponState* Inventory::GetWeaponState(Bible::Weapon weapon) {
    for (WeaponState& state : m_weaponStates) {
        if (state.weapon == weapon) return &state;
    }
    return nullptr;
}

WeaponState* Inventory::GetWeaponStateByName(const std::string& name) {
    for (int i = 0; i < m_weaponStates.size(); i++) {
        if (m_weaponStates[i].name == name) {
            return &m_weaponStates[i];
        }
    }
    return nullptr;
}

AmmoState* Inventory::GetAmmoState(Bible::Ammo ammo) {
    for (int i = 0; i < m_ammoStates.size(); i++) {
        if (m_ammoStates[i].ammo == ammo) {
            return &m_ammoStates[i];
        }
    }
    return nullptr;
}

}
