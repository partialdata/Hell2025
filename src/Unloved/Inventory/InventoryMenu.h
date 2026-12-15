#pragma once

#include "Hell/Common/Enums.h"
#include "Unloved/Common/Enums.h"
#include "Unloved/Objects/Renderables/MeshNodes.h"

#include <string>

namespace Unloved::Bible {
    struct ItemInfo;
}

namespace Unloved {
    struct Inventory;
    struct Player;

    class InventoryMenu {
    public:
        void Open(InventoryState state);
        void Close();
        void Update(Inventory& inventory, Player& player, float deltaTime);
        void SubmitRenderItems(const Inventory& inventory, const Player& player) const;
        InventoryState GetState() const { return m_state; }
        bool IsOpen() const { return m_state != InventoryState::CLOSED; }
        bool IsClosed() const { return !IsOpen(); }
        const std::vector<RenderItem>& GetExamineRenderItems() const { return m_examineItemMeshNodes.GetRenderItems(); }

    private:
        const Bible::ItemInfo* GetSelectedItemInfo(const Inventory& inventory) const;
        void StepDirection(const Inventory& inventory, int dx, int dy);
        void UpdateExamineScreen(const Inventory& inventory, Player& player, float deltaTime);

        static int GetCellSizeInPixels();
        static void BlitInventoryBackground(glm::ivec2 origin, int width, int height);
        void BlitItemGrid(const Inventory& inventory, glm::ivec2 origin) const;
        static void BlitTheLine(glm::ivec2 origin, int columns, int width = 0);
        static void BlitCoinIcon(const glm::ivec2& origin);
        static void BlitGenericText(const std::string& text, const glm::ivec2& origin, Alignment alignment);
        void BlitItemButtons(glm::ivec2 origin, const Bible::ItemInfo& item, const Player& player) const;
        static void RenderButton(glm::ivec2 location, const std::string& letter, const std::string& description);

        glm::ivec2 m_selectedCell{0};
        InventoryState m_state = InventoryState::CLOSED;
        float m_examineRotationX = 0.0f;
        float m_examineRotationY = 0.0f;
        float m_examineZoom = 0.0f;
        MeshNodes m_examineItemMeshNodes;
    };
}
