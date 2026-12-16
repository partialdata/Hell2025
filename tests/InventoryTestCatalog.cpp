#include "Unloved/Bible/Bible.h"

namespace Unloved::Bible {

// The test target supplies catalog entries for inventory and checkout scenarios.
ItemInfo* GetItemInfoByName(const std::string& name) {
    static ItemInfo smallItem{.m_name = "Small item"};
    static ItemInfo wideItem{
        .m_name = "Wide item",
        .m_inventoryInfo = {.cellSize = 2},
    };
    static ItemInfo pills{
        .m_item = Item::PILLS,
        .m_name = "Pills",
        .m_type = ItemType::HEAL,
        .m_cost = 25,
    };
    static ItemInfo p90{
        .m_item = Item::P90,
        .m_name = "P90",
        .m_type = ItemType::WEAPON,
        .m_cost = 100,
        .m_inventoryInfo = {.cellSize = 2},
    };

    if (name == smallItem.m_name) return &smallItem;
    if (name == wideItem.m_name) return &wideItem;
    if (name == pills.m_name) return &pills;
    if (name == p90.m_name) return &p90;
    return nullptr;
}

const std::vector<std::string>& GetWeaponNameList() {
    static const std::vector<std::string> names{"P90"};
    return names;
}

WeaponInfo* GetWeaponInfoByName(const std::string& name) {
    static WeaponInfo p90{
        .weapon = Weapon::P90,
        .ammo = Ammo::P90,
        .type = WeaponType::AUTOMATIC,
        .magSize = 50,
    };
    return name == "P90" ? &p90 : nullptr;
}

int32_t GetWeaponMagSize(const std::string& name) {
    const auto* weapon = GetWeaponInfoByName(name);
    return weapon ? weapon->magSize : 0;
}

}
