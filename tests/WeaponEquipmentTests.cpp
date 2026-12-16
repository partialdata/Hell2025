#include "Hell/Common/Constants.h"
#include "Unloved/Weapons/WeaponEquipment.h"
#include "catch_amalgamated.hpp"

#include <array>

using Unloved::Bible::Weapon;
using Unloved::WeaponEquipment;
using Unloved::WeaponState;

TEST_CASE("Weapon cycling skips unowned and undefined weapons", "[equipment]") {
    const std::array weapons{
        WeaponState{.weapon = Weapon::GLOCK, .has = true},
        WeaponState{.weapon = Weapon::AKS74U},
        WeaponState{.weapon = Weapon::UNDEFINED, .has = true},
        WeaponState{.weapon = Weapon::P90, .has = true},
    };
    WeaponEquipment equipment;
    equipment.SetSelectedWeapon(Weapon::GLOCK);

    const auto* next = equipment.FindNextOwnedWeapon(weapons);
    REQUIRE(next != nullptr);
    CHECK(next->weapon == Weapon::P90);
    CHECK(equipment.GetSelectedWeapon() == Weapon::GLOCK);
}

TEST_CASE("Weapon cycling wraps to the first owned weapon", "[equipment]") {
    const std::array weapons{
        WeaponState{.weapon = Weapon::KNIFE},
        WeaponState{.weapon = Weapon::GLOCK, .has = true},
        WeaponState{.weapon = Weapon::P90, .has = true},
    };
    WeaponEquipment equipment;
    equipment.SetSelectedWeapon(Weapon::P90);

    const auto* next = equipment.FindNextOwnedWeapon(weapons);
    REQUIRE(next != nullptr);
    CHECK(next->weapon == Weapon::GLOCK);
}

TEST_CASE("Weapon cycling starts with the first owned weapon when selection is absent", "[equipment]") {
    const std::array weapons{
        WeaponState{.weapon = Weapon::KNIFE},
        WeaponState{.weapon = Weapon::GLOCK, .has = true},
        WeaponState{.weapon = Weapon::P90, .has = true},
    };
    WeaponEquipment equipment;

    SECTION("No weapon has been selected") {
        CHECK(equipment.GetSelectedWeapon() == Weapon::UNDEFINED);
    }
    SECTION("The selected weapon is missing from the loadout") {
        equipment.SetSelectedWeapon(Weapon::TOKAREV);
    }

    const auto* next = equipment.FindNextOwnedWeapon(weapons);
    REQUIRE(next != nullptr);
    CHECK(next->weapon == Weapon::GLOCK);
}

TEST_CASE("Weapon cycling keeps the only owned weapon available", "[equipment]") {
    const std::array weapons{
        WeaponState{.weapon = Weapon::GLOCK, .has = true},
    };
    WeaponEquipment equipment;
    equipment.SetSelectedWeapon(Weapon::GLOCK);

    const auto* next = equipment.FindNextOwnedWeapon(weapons);
    REQUIRE(next != nullptr);
    CHECK(next->weapon == Weapon::GLOCK);
}

TEST_CASE("Weapon cycling has no result for an empty or unowned loadout", "[equipment]") {
    const std::array weapons{
        WeaponState{.weapon = Weapon::KNIFE},
        WeaponState{.weapon = Weapon::GLOCK},
    };
    WeaponEquipment equipment;

    CHECK(equipment.FindNextOwnedWeapon({}) == nullptr);
    CHECK(equipment.FindNextOwnedWeapon(weapons) == nullptr);
}
