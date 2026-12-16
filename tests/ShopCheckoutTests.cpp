#include "Unloved/Characters/Mermaids/Mermaid/Mermaid.h"
#include "Unloved/Inventory/Inventory.h"
#include "Unloved/Systems/Shop/ShopCheckout.h"
#include "catch_amalgamated.hpp"

using Unloved::Bible::Ammo;
using Unloved::Bible::Weapon;
using Unloved::Shop::Checkout;
using Unloved::Shop::PurchaseResult;

bool Unloved::Mermaid::TryStartPeepShow() {
    FAIL("An item purchase must not start the shopkeeper's show");
}

namespace {
    struct ShopFixture {
        Unloved::Inventory stock;
        Unloved::Inventory buyer;
        Unloved::Mermaid shopkeeper;
        int cash = 200;

        ShopFixture() {
            buyer.Init();
            REQUIRE(stock.AddInventoryItem("P90"));
            REQUIRE(stock.AddInventoryItem("Pills"));
        }
    };
}

TEST_CASE_METHOD(ShopFixture, "Buying a weapon grants it and charges the listed price once", "[shop]") {
    REQUIRE(Checkout("P90", stock, buyer, cash, shopkeeper) == PurchaseResult::WeaponPurchased);

    CHECK(cash == 100);
    REQUIRE(buyer.GetItems().size() == 1);
    CHECK(buyer.HasItem("P90"));
    const auto* weapon = buyer.GetWeaponState(Weapon::P90);
    REQUIRE(weapon != nullptr);
    CHECK(weapon->has);
    CHECK(weapon->ammoInMag == 50);
}

TEST_CASE_METHOD(ShopFixture, "Buying a consumable adds one item and charges the listed price", "[shop]") {
    REQUIRE(Checkout("Pills", stock, buyer, cash, shopkeeper) == PurchaseResult::ItemPurchased);

    CHECK(cash == 175);
    REQUIRE(buyer.GetItems().size() == 1);
    CHECK(buyer.HasItem("Pills"));
}

TEST_CASE_METHOD(ShopFixture, "Checkout leaves cash and inventory intact when the buyer cannot afford the item", "[shop]") {
    cash = 24;
    REQUIRE(buyer.AddInventoryItem("Small item"));

    CHECK(Checkout("Pills", stock, buyer, cash, shopkeeper) == PurchaseResult::InsufficientFunds);
    CHECK(cash == 24);
    REQUIRE(buyer.GetItems().size() == 1);
    CHECK(buyer.HasItem("Small item"));
}

TEST_CASE_METHOD(ShopFixture, "A full inventory blocks a weapon purchase without granting ownership or ammo", "[shop]") {
    const int capacity = buyer.GetGridCountX() * buyer.GetGridCountY();
    for (int index = 0; index < capacity; ++index) {
        REQUIRE(buyer.AddInventoryItem("Small item"));
    }

    CHECK(Checkout("P90", stock, buyer, cash, shopkeeper) == PurchaseResult::InventoryFull);
    CHECK(cash == 200);
    REQUIRE(buyer.GetItems().size() == capacity);
    CHECK_FALSE(buyer.HasItem("P90"));
    const auto* weapon = buyer.GetWeaponState(Weapon::P90);
    const auto* ammo = buyer.GetAmmoState(Ammo::P90);
    REQUIRE(weapon != nullptr);
    REQUIRE(ammo != nullptr);
    CHECK_FALSE(weapon->has);
    CHECK(ammo->ammoOnHand == 0);
}

TEST_CASE_METHOD(ShopFixture, "Buying a weapon twice preserves the first purchase", "[shop]") {
    REQUIRE(Checkout("P90", stock, buyer, cash, shopkeeper) == PurchaseResult::WeaponPurchased);
    const auto* ammoAfterPurchase = buyer.GetAmmoState(Ammo::P90);
    REQUIRE(ammoAfterPurchase != nullptr);
    const int reserveAfterPurchase = ammoAfterPurchase->ammoOnHand;

    CHECK(Checkout("P90", stock, buyer, cash, shopkeeper) == PurchaseResult::AlreadyOwned);
    CHECK(cash == 100);
    REQUIRE(buyer.GetItems().size() == 1);
    CHECK(buyer.HasItem("P90"));
    const auto* ammoAfterRejection = buyer.GetAmmoState(Ammo::P90);
    REQUIRE(ammoAfterRejection != nullptr);
    CHECK(ammoAfterRejection->ammoOnHand == reserveAfterPurchase);
}
