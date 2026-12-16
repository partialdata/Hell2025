#include "Unloved/Bible/Bible.h"

namespace Unloved::Bible {

// The test target supplies just the catalog queries used by Inventory.cpp.
ItemInfo* GetItemInfoByName(const std::string& name) {
    static ItemInfo smallItem{.m_name = "Small item"};
    static ItemInfo wideItem{
        .m_name = "Wide item",
        .m_inventoryInfo = {.cellSize = 2},
    };

    if (name == smallItem.m_name) return &smallItem;
    if (name == wideItem.m_name) return &wideItem;
    return nullptr;
}

const std::vector<std::string>& GetWeaponNameList() {
    static const std::vector<std::string> names;
    return names;
}

WeaponInfo* GetWeaponInfoByName(const std::string&) {
    return nullptr;
}

int32_t GetWeaponMagSize(const std::string&) {
    return 0;
}

}
