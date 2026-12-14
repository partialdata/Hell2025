#pragma once

#include <string>

namespace Unloved {
    struct Inventory;
    struct Mermaid;

    namespace Shop {
        enum class PurchaseResult {
            Unavailable,
            AlreadyOwned,
            ShowInProgress,
            InsufficientFunds,
            InventoryFull,
            WeaponPurchased,
            ItemPurchased,
            ShowPurchased
        };

        PurchaseResult Checkout(const std::string& itemName, const Inventory& stock,
                                Inventory& buyerInventory, int& balance, Mermaid& shopkeeper);
    }
}
