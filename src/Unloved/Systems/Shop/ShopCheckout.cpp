#include "ShopCheckout.h"

#include "Unloved/Bible/Bible.h"
#include "Unloved/Characters/Mermaids/Mermaid/Mermaid.h"
#include "Unloved/Inventory/Inventory.h"

namespace Unloved::Shop {
    PurchaseResult Checkout(const std::string& itemName, const Inventory& stock,
                            Inventory& buyerInventory, int& balance, Mermaid& shopkeeper) {
        if (!stock.HasItem(itemName)) return PurchaseResult::Unavailable;

        const Bible::ItemInfo* item = Bible::GetItemInfoByName(itemName);
        if (!item || item->GetCost() < 0) return PurchaseResult::Unavailable;

        const int price = item->GetCost();
        const ItemType type = item->GetType();
        const bool isWeapon = type == ItemType::WEAPON;
        const bool isShow = item->GetItem() == Bible::Item::PEEP_SHOW;
        const WeaponInfo* weapon = isWeapon ? Bible::GetWeaponInfoByName(itemName) : nullptr;
        const WeaponState* weaponState = isWeapon ? buyerInventory.GetWeaponStateByName(itemName) : nullptr;

        if (isWeapon && (!weapon || !weaponState)) return PurchaseResult::Unavailable;
        if (isWeapon && (weaponState->has || buyerInventory.HasItem(itemName))) return PurchaseResult::AlreadyOwned;
        if (isShow && shopkeeper.GetPeepShowTimeRemaining() > 0.0f) return PurchaseResult::ShowInProgress;
        if (!isWeapon && !isShow && type != ItemType::HEAL) return PurchaseResult::Unavailable;
        if (balance < price) return PurchaseResult::InsufficientFunds;

        PurchaseResult result;
        if (isShow) {
            if (!shopkeeper.TryStartPeepShow()) return PurchaseResult::ShowInProgress;
            result = PurchaseResult::ShowPurchased;
        }
        else if (isWeapon) {
            // GiveWeapon also serves the default loadout, where owning a weapon can outlive a full grid.
            if (!buyerInventory.CanFitItem(item->GetCellSize())) {
                return PurchaseResult::InventoryFull;
            }
            buyerInventory.GiveWeapon(itemName);
            if (weapon->ammo != Bible::Ammo::UNDEFINED && price > 0) {
                buyerInventory.GiveAmmo(weapon->ammo, price);
            }
            result = PurchaseResult::WeaponPurchased;
        }
        else {
            if (!buyerInventory.AddInventoryItem(itemName)) return PurchaseResult::InventoryFull;
            result = PurchaseResult::ItemPurchased;
        }

        balance -= price;
        return result;
    }
}
