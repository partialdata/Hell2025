#include "Unloved/Inventory/Inventory.h"
#include "catch_amalgamated.hpp"

using Unloved::Inventory;

TEST_CASE("Removing a two-cell item frees both cells and reindexes its neighbor", "[inventory]") {
    Inventory inventory;
    inventory.Init();
    REQUIRE(inventory.AddInventoryItem("Wide item"));
    REQUIRE(inventory.AddInventoryItem("Small item"));

    CHECK(inventory.GetItemIndexAtCell(0, 0) == 0);
    CHECK(inventory.GetItemIndexAtCell(1, 0) == 0);
    CHECK(inventory.GetItemIndexAtCell(2, 0) == 1);

    inventory.RemoveItemByIndex(0);

    REQUIRE(inventory.GetItems().size() == 1);
    CHECK(inventory.GetItemIndexAtCell(0, 0) == -1);
    CHECK(inventory.GetItemIndexAtCell(1, 0) == -1);
    CHECK(inventory.GetItemIndexAtCell(2, 0) == 0);
    CHECK(inventory.GetItems()[0].m_name == "Small item");

    REQUIRE(inventory.AddInventoryItem("Wide item"));
    CHECK(inventory.GetItemIndexAtCell(0, 0) == 1);
    CHECK(inventory.GetItemIndexAtCell(1, 0) == 1);
    CHECK(inventory.GetItemIndexAtCell(2, 0) == 0);
}

TEST_CASE("A full grid rejects an item without changing its contents", "[inventory]") {
    Inventory inventory;
    inventory.Init();
    const int columns = inventory.GetGridCountX();
    const int rows = inventory.GetGridCountY();
    for (int index = 0; index < columns * rows; ++index) {
        REQUIRE(inventory.AddInventoryItem("Small item"));
    }
    const auto originalItems = inventory.GetItems();

    CHECK_FALSE(inventory.CanFitItem(1));
    CHECK_FALSE(inventory.AddInventoryItem("Wide item"));

    REQUIRE(inventory.GetItems().size() == originalItems.size());
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const int index = row * columns + column;
            CAPTURE(row, column);
            CHECK(inventory.GetItemIndexAtCell(column, row) == index);
            CHECK(inventory.GetItems()[index].m_name == originalItems[index].m_name);
            CHECK(inventory.GetItems()[index].m_gridLocation == originalItems[index].m_gridLocation);
        }
    }
}
