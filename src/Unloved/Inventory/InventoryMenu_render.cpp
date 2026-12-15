#include "InventoryMenu.h"

#include "Hell/Logging.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Hell/UI/TextBlitter.h"
#include "Hell/UI/UIBackEnd.h"

#include "Unloved/Bible/Bible.h"
#include "Unloved/Config/Config.h"
#include "Unloved/Inventory/Inventory.h"
#include "Unloved/Player/Player.h"
#include "Unloved/Session/Session.h"
#include "Unloved/Viewport/ViewportManager.h"

#include <algorithm>
#include <iostream> // TODO: cleanup logging
#include <sstream>

namespace Unloved {

namespace {
    struct InventoryStyle {
        int invOriginX = 100;
        int invOriginY = 100;
        int gridMargin = 49;
        int theLinePadding = 30;
        int itemHeadingTopPadding = 32;
        int itemDescriptionTopPadding = 18;
        int itemButtonsTopPadding = 35;
        int itemButtonLineHeight = 31;
        std::string itemHeadingFont = "BebasNeue";
        std::string itemDescriptionFont = "RobotoCondensed";
    };
    const InventoryStyle style;

    struct InventoryLocations {
        glm::ivec2 background{};
        glm::ivec2 itemGrid{};
        glm::ivec2 itemHeading{};
        glm::ivec2 itemDescription{};
        glm::ivec2 itemButtons{};
        glm::ivec2 theLine{};
    };

    void BlitItemHeading(glm::ivec2 origin, const std::string& heading) {
        if (heading.empty()) return;
        UIBackEnd::BlitText("[COL=0.839,0.784,0.635]" + heading, style.itemHeadingFont,
                          origin, Alignment::TOP_LEFT, 1.0f, TextureFilter::LINEAR);
    }

    void BlitItemDescription(glm::ivec2 origin, const std::string& description) {
        if (description.empty()) return;
        UIBackEnd::BlitText("[COL=0.839,0.784,0.635]" + description, style.itemDescriptionFont,
                          origin, Alignment::TOP_LEFT, 1.0f, TextureFilter::LINEAR);
    }
    std::string WrapShopDescription(const std::string& description, const std::string& font, int width) {
        std::istringstream paragraphs(description);
        std::string wrapped;
        std::string paragraph;
        bool firstParagraph = true;
        while (std::getline(paragraphs, paragraph)) {
            if (!firstParagraph) wrapped += '\n';
            firstParagraph = false;

            std::istringstream words(paragraph);
            std::string word;
            std::string line;
            while (words >> word) {
                const std::string candidate = line.empty() ? word : line + ' ' + word;
                if (!line.empty() && TextBlitter::GetTextSize(candidate, font, 1.0f).x > width) {
                    wrapped += line + '\n';
                    line = word;
                }
                else {
                    line = candidate;
                }
            }
            wrapped += line;
        }
        return wrapped;
    }
}

int InventoryMenu::GetCellSizeInPixels() {
    static int size = 0;
    if (size == 0) {
        if (Texture* texture = Hell::ResourceManager::GetTextureByName("InvSquare_Size1")) {
            size = texture->GetWidth();
        }
    }
    return size;
}

void InventoryMenu::SubmitRenderItems(const Inventory& inventory, const Player& player) const {
    InventoryLocations locations;
    const Bible::ItemInfo* item = GetSelectedItemInfo(inventory);
    const std::string heading = item ? item->m_inventoryInfo.heading : "";
    const std::string description = item ? item->m_inventoryInfo.description : "";
    const glm::ivec2 headingSize = item ? TextBlitter::GetTextSize(heading, style.itemHeadingFont, 1.0f) : glm::ivec2(0);
    const glm::ivec2 gridSize = GetCellSizeInPixels() * glm::ivec2(inventory.GetGridCountX(), inventory.GetGridCountY());
    const int viewportIndex = player.GetViewportIndex();
    if (m_state == InventoryState::MAIN_SCREEN) {
        const glm::ivec2 descriptionSize = item ? TextBlitter::GetTextSize(description, style.itemDescriptionFont, 1.0f) : glm::ivec2(0);
        locations.background = glm::ivec2(style.invOriginX, style.invOriginY);
        locations.itemGrid = locations.background + glm::ivec2(style.gridMargin);
        locations.theLine = locations.itemGrid + glm::ivec2(0, gridSize.y + style.theLinePadding);
        locations.itemHeading = locations.theLine + glm::ivec2(0, style.itemHeadingTopPadding);
        locations.itemDescription = locations.itemHeading + glm::ivec2(0, headingSize.y + style.itemDescriptionTopPadding);
        locations.itemButtons = locations.itemDescription + glm::ivec2(0, descriptionSize.y + style.itemButtonsTopPadding);

        int width = gridSize.x + (style.gridMargin * 2);
        int height = 880;

        if (Unloved::Session::GetSplitscreenMode() == SplitscreenMode::TWO_PLAYER) {
            const Resolutions& resolutions = Config::GetResolutions();
            const int halfScreenHeight = resolutions.ui.y / 2;

            int magicExtraWidth = 400;
            width = gridSize.x + (style.gridMargin * 2) + magicExtraWidth;
            height = gridSize.y + (style.gridMargin * 2);

            const int newInvOrigin = (halfScreenHeight - height) / 2;

            if (viewportIndex == 0) {
                locations.background = glm::ivec2(newInvOrigin, newInvOrigin);
            }
            if (viewportIndex == 1) {
                locations.background = glm::ivec2(newInvOrigin, newInvOrigin + halfScreenHeight);
            }

            locations.itemGrid = locations.background + glm::ivec2(style.gridMargin);
            locations.theLine = locations.itemGrid + glm::ivec2(gridSize.x + style.theLinePadding, 0);
            locations.itemHeading = locations.theLine + glm::ivec2(0, style.itemHeadingTopPadding);
            locations.itemDescription = locations.itemHeading + glm::ivec2(0, headingSize.y + style.itemDescriptionTopPadding);
            locations.itemButtons = locations.itemDescription + glm::ivec2(0, descriptionSize.y + style.itemButtonsTopPadding);
        }

        BlitInventoryBackground(locations.background, width, height);
        BlitItemGrid(inventory, locations.itemGrid);
        BlitTheLine(locations.theLine, inventory.GetGridCountX());
        BlitItemHeading(locations.itemHeading, heading);
        BlitItemDescription(locations.itemDescription, description);
        if (item) BlitItemButtons(locations.itemButtons, *item, player);
    }

    if (m_state == InventoryState::SHOP) {
        const Viewport* viewport = ViewportManager::GetViewportByIndex(viewportIndex);
        if (!viewport || !viewport->IsVisible()) return;

        const glm::vec2 uiSize = Config::GetResolutions().ui;
        const glm::ivec2 viewportOrigin(uiSize * viewport->GetPosition());
        const glm::ivec2 viewportSize(uiSize * viewport->GetSize());

        constexpr int viewportMargin = 16;
        constexpr int preferredDetailsWidth = 400;
        const int width = std::min(gridSize.x + 2 * style.gridMargin + preferredDetailsWidth,
                                   viewportSize.x - 2 * viewportMargin);
        const int descriptionWidth = width - 2 * style.gridMargin - gridSize.x - style.theLinePadding;
        if (descriptionWidth <= 0) return;

        const std::string wrappedDescription = WrapShopDescription(description, style.itemDescriptionFont, descriptionWidth);
        const int descriptionHeight = wrappedDescription.empty() ? 0 : TextBlitter::GetTextSize(wrappedDescription, style.itemDescriptionFont, 1.0f).y;
        const int detailsHeight = style.itemHeadingTopPadding + headingSize.y +
                                  style.itemDescriptionTopPadding + descriptionHeight +
                                  style.itemButtonsTopPadding + style.itemButtonLineHeight;
        const int height = std::max(gridSize.y, detailsHeight) + 2 * style.gridMargin;
        const int x = viewportSize.x - width - viewportMargin;
        const int y = std::max(viewportMargin, (viewportSize.y - height) / 2);
        locations.background = viewportOrigin + glm::ivec2(x, y);

        locations.itemGrid = locations.background + glm::ivec2(style.gridMargin);
        locations.theLine = locations.itemGrid + glm::ivec2(gridSize.x + style.theLinePadding, 0);
        locations.itemHeading = locations.theLine + glm::ivec2(0, style.itemHeadingTopPadding);
        locations.itemDescription = locations.itemHeading + glm::ivec2(0, headingSize.y + style.itemDescriptionTopPadding);
        locations.itemButtons = locations.itemDescription + glm::ivec2(0, descriptionHeight + style.itemButtonsTopPadding);

        BlitInventoryBackground(locations.background, width, height);
        BlitItemGrid(inventory, locations.itemGrid);
        BlitTheLine(locations.theLine, inventory.GetGridCountX(), descriptionWidth);
        BlitItemHeading(locations.itemHeading, heading);
        if (!wrappedDescription.empty()) BlitGenericText(wrappedDescription, locations.itemDescription, Alignment::TOP_LEFT);
        if (item) BlitItemButtons(locations.itemButtons, *item, player);

        if (item) {
            constexpr int coinMargin = 13;
            const glm::ivec2 coinIconLocation = locations.itemHeading + glm::ivec2(headingSize.x + coinMargin, 16);
            const glm::ivec2 priceLocation = coinIconLocation + glm::ivec2(22, 0);
            BlitCoinIcon(coinIconLocation);
            BlitGenericText(std::to_string(item->GetCost()), priceLocation, Alignment::TOP_LEFT);
        }
    }

}

void InventoryMenu::BlitInventoryBackground(glm::ivec2 origin, int width, int height) {
    Texture* bgTexture = Hell::ResourceManager::GetTextureByName("inv_background");
    Texture* borderTexture = Hell::ResourceManager::GetTextureByName("inv_border");
    Texture* cornerTexture = Hell::ResourceManager::GetTextureByName("inv_border_corner");

    if (!bgTexture) return;
    if (!borderTexture) return;
    if (!cornerTexture) return;

    // Clip rect in top left origin pixels
    int clipMinX = origin.x;
    int clipMinY = origin.y;
    int clipMaxX = origin.x + width;
    int clipMaxY = origin.y + height;

    // Blit background
    const int bgWidth = std::max(1, bgTexture->GetWidth());
    const int bgHeight = std::max(1, bgTexture->GetHeight());
    const int bgCellCountX = (width + bgWidth - 1) / bgWidth;
    const int bgCellCountY = (height + bgHeight - 1) / bgHeight;

    for (int x = 0; x < bgCellCountX; ++x) {
        for (int y = 0; y < bgCellCountY; ++y) {
            BlitTextureInfo info{};
            info.textureName = bgTexture->GetFileName();
            info.location = glm::ivec2(origin.x + (x * bgWidth), origin.y + (y * bgHeight));
            info.alignment = Alignment::TOP_LEFT;
            info.textureFilter = TextureFilter::LINEAR;
            info.clipMinX = clipMinX;
            info.clipMinY = clipMinY;
            info.clipMaxX = clipMaxX;
            info.clipMaxY = clipMaxY;
            UIBackEnd::BlitTexture(info);
        }
    }

    // Blit border
    const int borderWidth = std::max(1, borderTexture->GetWidth());
    const int borderHeight = std::max(1, borderTexture->GetHeight());
    const int borderCellCountX = (width + borderWidth - 1) / borderWidth;
    const int borderCellCountY = (height + borderHeight - 1) / borderHeight;

    for (int x = 0; x < borderCellCountX; ++x) {
        BlitTextureInfo info{};
        info.textureName = borderTexture->GetFileName();
        info.textureFilter = TextureFilter::LINEAR;
        info.clipMinX = clipMinX;
        info.clipMinY = clipMinY;
        info.clipMaxX = clipMaxX;
        info.clipMaxY = clipMaxY;

        // Top
        info.location = glm::ivec2(origin.x + (x * borderWidth), origin.y);
        info.alignment = Alignment::TOP_LEFT;
        UIBackEnd::BlitTexture(info);

        // Bottom
        info.location = glm::ivec2(origin.x + (x * borderWidth) + width, origin.y + height);
        info.alignment = Alignment::TOP_LEFT;
        info.rotation = HELL_PI;
        UIBackEnd::BlitTexture(info);
    }

    for (int y = 0; y < borderCellCountY; ++y) {
        BlitTextureInfo info{};
        info.textureName = borderTexture->GetFileName();
        info.textureFilter = TextureFilter::LINEAR;
        info.clipMinX = clipMinX;
        info.clipMinY = clipMinY;
        info.clipMaxX = clipMaxX;
        info.clipMaxY = clipMaxY;

        // Left
        info.location = glm::ivec2(origin.x, origin.y - (y * borderWidth) + height);
        info.alignment = Alignment::TOP_LEFT;
        info.rotation = HELL_PI * -0.5f;
        UIBackEnd::BlitTexture(info);

        // Right
        info.location = glm::ivec2(origin.x + width, origin.y + (y * borderWidth));
        info.alignment = Alignment::TOP_LEFT;
        info.rotation = HELL_PI * 0.5f;
        UIBackEnd::BlitTexture(info);
    }

    // Top left corner
    BlitTextureInfo info{};
    info.textureName = cornerTexture->GetFileName();
    info.textureFilter = TextureFilter::LINEAR;
    info.clipMinX = clipMinX;
    info.clipMinY = clipMinY;
    info.clipMaxX = clipMaxX;
    info.clipMaxY = clipMaxY;
    info.location = glm::ivec2(origin.x, origin.y);
    info.alignment = Alignment::TOP_LEFT;
    info.rotation = 0.0f;
    UIBackEnd::BlitTexture(info);

    // Top right
    info.location = glm::ivec2(origin.x + width, origin.y);
    info.alignment = Alignment::TOP_LEFT;
    info.rotation = HELL_PI * 0.5f;
    UIBackEnd::BlitTexture(info);

    // Bottom left
    info.location = glm::ivec2(origin.x, origin.y + height);
    info.alignment = Alignment::TOP_LEFT;
    info.rotation = HELL_PI * 1.5f;
    UIBackEnd::BlitTexture(info);

    // Bottom right
    info.location = glm::ivec2(origin.x + width, origin.y + height);
    info.alignment = Alignment::TOP_LEFT;
    info.rotation = HELL_PI;
    UIBackEnd::BlitTexture(info);
}

void InventoryMenu::BlitItemGrid(const Inventory& inventory, glm::ivec2 origin) const {
    const int columns = inventory.GetGridCountX();
    const int rows = inventory.GetGridCountY();
    const glm::ivec2 gridSize = GetCellSizeInPixels() * glm::ivec2(columns, rows);
    const auto& items = inventory.GetItems();
    Texture* squareSize1Texture = Hell::ResourceManager::GetTextureByName("InvSquare_Size1");
    Texture* squareSize2Texture = Hell::ResourceManager::GetTextureByName("InvSquare_Size2");
    Texture* squareSize3Texture = Hell::ResourceManager::GetTextureByName("InvSquare_Size3");
    Texture* squareSize1SelectedTexture = Hell::ResourceManager::GetTextureByName("InvSquare_Size1Selected");
    Texture* squareSize2SelectedTexture = Hell::ResourceManager::GetTextureByName("InvSquare_Size2Selected");
    Texture* squareSize3SelectedTexture = Hell::ResourceManager::GetTextureByName("InvSquare_Size3Selected");
    Texture* gridBorder = Hell::ResourceManager::GetTextureByName("Inv_GridBorder");
    Texture* gridBorderCorner = Hell::ResourceManager::GetTextureByName("Inv_GridBorderCorner");
    Texture* gridDivider = Hell::ResourceManager::GetTextureByName("Inv_GridDivider");

    if (!squareSize1Texture) return;
    if (!squareSize2Texture) return;
    if (!squareSize3Texture) return;
    if (!squareSize1SelectedTexture) return;
    if (!squareSize2SelectedTexture) return;
    if (!squareSize3SelectedTexture) return;
    if (!gridBorder) return;
    if (!gridBorderCorner) return;
    if (!gridDivider) return;

    // Render background squares (size 1)
    for (int x = 0; x < columns; x++) {
        for (int y = 0; y < rows; y++) {
            BlitTextureInfo blitTextureInfo;
            blitTextureInfo.textureName = squareSize1Texture->GetFileName();
            blitTextureInfo.location.x = origin.x + (GetCellSizeInPixels() * x);
            blitTextureInfo.location.y = origin.y + (GetCellSizeInPixels() * y);
            blitTextureInfo.alignment = Alignment::TOP_LEFT;
            blitTextureInfo.textureFilter = TextureFilter::LINEAR;
            UIBackEnd::BlitTexture(blitTextureInfo);
        }
    }

    // Render bigger background squares for items that need it (size 2 & 3)
    for (const InventoryItem& item : items) {
        int itemSize = Bible::GetInventoryItemSizeByName(item.m_name);
        if (itemSize <= 1) continue;

        BlitTextureInfo blitTextureInfo;
        blitTextureInfo.textureName = (itemSize == 2 ? squareSize2Texture->GetFileName() : squareSize3Texture->GetFileName());
        blitTextureInfo.location.x = origin.x + (GetCellSizeInPixels() * item.m_gridLocation.x);
        blitTextureInfo.location.y = origin.y + (GetCellSizeInPixels() * item.m_gridLocation.y);
        blitTextureInfo.alignment = Alignment::TOP_LEFT;
        blitTextureInfo.textureFilter = TextureFilter::LINEAR;
        blitTextureInfo.rotation = 0.0f;

        if (item.m_rotatedInGrid) {
            blitTextureInfo.rotation = HELL_PI * -0.5f;
            blitTextureInfo.location.y += ((itemSize - 1) * GetCellSizeInPixels()) - GetCellSizeInPixels();
        }

        UIBackEnd::BlitTexture(blitTextureInfo);
    }

    // Render the selected cell
    if (m_selectedCell.x >= 0 && m_selectedCell.x < columns && m_selectedCell.y >= 0 && m_selectedCell.y < rows) {
        int itemIndex = inventory.GetItemIndexAtCell(m_selectedCell.x, m_selectedCell.y);

        BlitTextureInfo blitTextureInfo;
        blitTextureInfo.alignment = Alignment::TOP_LEFT;
        blitTextureInfo.textureFilter = TextureFilter::LINEAR;

        if (itemIndex != -1 && itemIndex < (int)items.size()) {
            // Selection sits on an item, so snap to the item's anchor and use matching selected texture
            const InventoryItem& item = items[itemIndex];
            int itemSize = Bible::GetInventoryItemSizeByName(item.m_name);

            blitTextureInfo.textureName = (itemSize == 1) ? squareSize1SelectedTexture->GetFileName() :(itemSize == 2) ? squareSize2SelectedTexture->GetFileName() : squareSize3SelectedTexture->GetFileName();
            blitTextureInfo.location.x = origin.x + (GetCellSizeInPixels() * item.m_gridLocation.x);
            blitTextureInfo.location.y = origin.y + (GetCellSizeInPixels() * item.m_gridLocation.y);
            blitTextureInfo.rotation = 0.0f;

            if (item.m_rotatedInGrid) {
                blitTextureInfo.rotation = HELL_PI * -0.5f;
                blitTextureInfo.location.y += ((itemSize - 1) * GetCellSizeInPixels()) - GetCellSizeInPixels();
            }
        }
        else {
            // For empty cells, use the single size 1 selected highlight
            blitTextureInfo.textureName = squareSize1SelectedTexture->GetFileName();
            blitTextureInfo.location.x = origin.x + (GetCellSizeInPixels() * m_selectedCell.x);
            blitTextureInfo.location.y = origin.y + (GetCellSizeInPixels() * m_selectedCell.y);
        }

        UIBackEnd::BlitTexture(blitTextureInfo);
    }

    // Icons
    for (const InventoryItem& item : items) {
        const glm::ivec2 itemLocation = origin + GetCellSizeInPixels() * item.m_gridLocation;
        const Bible::ItemInfo* itemInfo = Bible::GetItemInfoByName(item.m_name);
        if (!itemInfo) continue;

        if (itemInfo->GetType() == ItemType::SERVICE) {
            const int halfCell = GetCellSizeInPixels() / 2;
            BlitGenericText("SHOW", itemLocation + glm::ivec2(halfCell), Alignment::CENTERED);
            continue;
        }

        std::string textureName = "InvItem_" + item.m_name;
        Texture* texture = Hell::ResourceManager::GetTextureByName(textureName);
        if (!texture) {
            std::cout << "Could not render inventory icon for '" << item.m_name << "' coz ;" << textureName << "' was not found\n";
            continue;
        }

        // Render icon
        BlitTextureInfo blitTextureInfo;
        blitTextureInfo.textureName = textureName;
        blitTextureInfo.location = itemLocation;
        blitTextureInfo.alignment = Alignment::TOP_LEFT;
        blitTextureInfo.textureFilter = TextureFilter::LINEAR;

        if (item.m_rotatedInGrid) {
            blitTextureInfo.rotation = HELL_PI * -0.5f;
            blitTextureInfo.location.y += GetCellSizeInPixels();
        }

        UIBackEnd::BlitTexture(blitTextureInfo);
    }

    // Grid border
    for (int x = 0; x < columns; x++) {
        BlitTextureInfo blitTextureInfo;
        blitTextureInfo.textureName = gridBorder->GetFileName();
        blitTextureInfo.location.x = origin.x + (GetCellSizeInPixels() * x);
        blitTextureInfo.location.y = origin.y;
        blitTextureInfo.alignment = Alignment::CENTERED_VERTICAL;
        blitTextureInfo.textureFilter = TextureFilter::LINEAR;
        UIBackEnd::BlitTexture(blitTextureInfo);

        blitTextureInfo.location.x = origin.x + (GetCellSizeInPixels() * (x + 1));
        blitTextureInfo.location.y = origin.y + gridSize.y;
        blitTextureInfo.rotation = HELL_PI;
        blitTextureInfo.alignment = Alignment::CENTERED_VERTICAL;
        UIBackEnd::BlitTexture(blitTextureInfo);
    }

    for (int y = 0; y < rows; y++) {
        BlitTextureInfo blitTextureInfo;
        blitTextureInfo.textureName = gridBorder->GetFileName();
        blitTextureInfo.location.x = origin.x;
        blitTextureInfo.location.y = origin.y + (GetCellSizeInPixels() * (y + 1));
        blitTextureInfo.alignment = Alignment::CENTERED_VERTICAL;
        blitTextureInfo.textureFilter = TextureFilter::LINEAR;
        blitTextureInfo.rotation = HELL_PI * -0.5f;
        UIBackEnd::BlitTexture(blitTextureInfo);

        blitTextureInfo.location.x = origin.x + gridSize.x;
        blitTextureInfo.location.y = origin.y + (GetCellSizeInPixels() * y);
        blitTextureInfo.rotation = HELL_PI;
        blitTextureInfo.alignment = Alignment::CENTERED_VERTICAL;
        blitTextureInfo.rotation = HELL_PI * 0.5f;
        UIBackEnd::BlitTexture(blitTextureInfo);
    }

    // Grid border corners
    BlitTextureInfo blitTextureInfo;
    blitTextureInfo.textureName = gridBorderCorner->GetFileName();
    blitTextureInfo.textureFilter = TextureFilter::LINEAR;
    blitTextureInfo.location.x = origin.x;
    blitTextureInfo.location.y = origin.y;
    blitTextureInfo.rotation = 0.0f;
    blitTextureInfo.alignment = Alignment::CENTERED;
    UIBackEnd::BlitTexture(blitTextureInfo);

    blitTextureInfo.location.x = origin.x + gridSize.x;
    blitTextureInfo.location.y = origin.y;
    blitTextureInfo.rotation = HELL_PI * 0.5f;
    blitTextureInfo.alignment = Alignment::CENTERED;
    UIBackEnd::BlitTexture(blitTextureInfo);

    blitTextureInfo.location.x = origin.x;
    blitTextureInfo.location.y = origin.y + gridSize.y;
    blitTextureInfo.rotation = HELL_PI * -0.5f;
    blitTextureInfo.alignment = Alignment::CENTERED;
    UIBackEnd::BlitTexture(blitTextureInfo);

    blitTextureInfo.location.x = origin.x + gridSize.x;
    blitTextureInfo.location.y = origin.y + gridSize.y;
    blitTextureInfo.rotation = HELL_PI;
    blitTextureInfo.alignment = Alignment::CENTERED;
    UIBackEnd::BlitTexture(blitTextureInfo);

    // Grid dividers horizontal
    for (int x = 0; x < columns; x++) {
        for (int y = 0; y < rows - 1; y++) {
            int itemIndex = inventory.GetItemIndexAtCell(x, y);
            int nextItemIndex = inventory.GetItemIndexAtCell(x, y + 1);

            if (itemIndex != nextItemIndex || nextItemIndex == -1) {
                BlitTextureInfo blitTextureInfo;
                blitTextureInfo.textureName = gridDivider->GetFileName();
                blitTextureInfo.textureFilter = TextureFilter::LINEAR;
                blitTextureInfo.location.y = origin.y + ((y + 1) * GetCellSizeInPixels());
                blitTextureInfo.location.x = origin.x + (x * GetCellSizeInPixels());
                blitTextureInfo.rotation = 0.0f;
                blitTextureInfo.alignment = Alignment::CENTERED_VERTICAL;
                blitTextureInfo.colorTint = glm::vec4(glm::vec3(0.9f), 1.0f);
                UIBackEnd::BlitTexture(blitTextureInfo);
            }
        }
    }

    // Grid dividers vertical
    for (int x = 0; x < columns - 1; x++) {
        for (int y = 0; y < rows; y++) {
            int itemIndex = inventory.GetItemIndexAtCell(x, y);
            int nextItemIndex = inventory.GetItemIndexAtCell(x + 1, y);

            if (itemIndex != nextItemIndex || nextItemIndex == -1) {
                BlitTextureInfo blitTextureInfo;
                blitTextureInfo.textureName = gridDivider->GetFileName();
                blitTextureInfo.textureFilter = TextureFilter::LINEAR;
                blitTextureInfo.location.x = origin.x + ((x + 1) * GetCellSizeInPixels());
                blitTextureInfo.location.y = origin.y + (y * GetCellSizeInPixels());
                blitTextureInfo.rotation = HELL_PI * 0.5f;
                blitTextureInfo.alignment = Alignment::CENTERED_VERTICAL;
                blitTextureInfo.colorTint = glm::vec4(glm::vec3(0.9), 1.0f);
                UIBackEnd::BlitTexture(blitTextureInfo);
            }
        }
    }
}


void InventoryMenu::BlitCoinIcon(const glm::ivec2& origin) {
    BlitTextureInfo blitTextureInfo;
    blitTextureInfo.textureName = "CoinIcon";
    blitTextureInfo.location = origin;
    blitTextureInfo.alignment = Alignment::TOP_LEFT;
    blitTextureInfo.textureFilter = TextureFilter::LINEAR;
    UIBackEnd::BlitTexture(blitTextureInfo);
}

void InventoryMenu::BlitTheLine(glm::ivec2 origin, int columns, int width) {
    BlitTextureInfo blitTextureInfo;
    blitTextureInfo.textureName = "Inv_TheLine";
    blitTextureInfo.location = origin;
    blitTextureInfo.alignment = Alignment::TOP_LEFT;
    blitTextureInfo.textureFilter = TextureFilter::LINEAR;
    if (width > 0) blitTextureInfo.clipMaxX = origin.x + width;

    for (int x = 0; x < columns; x++) {
        blitTextureInfo.location.x = origin.x + (GetCellSizeInPixels() * x);
        blitTextureInfo.location.y = origin.y;
        UIBackEnd::BlitTexture(blitTextureInfo);
    }
}

void InventoryMenu::BlitGenericText(const std::string& text, const glm::ivec2& origin, Alignment alignment) {
    UIBackEnd::BlitText("[COL=0.839,0.784,0.635]" + text, style.itemDescriptionFont, origin, alignment, 1.0f, TextureFilter::LINEAR);
}

void InventoryMenu::BlitItemButtons(glm::ivec2 origin, const Bible::ItemInfo& item, const Player& player) const {
    glm::ivec2 buttonLocation = origin;

    if (m_state == InventoryState::SHOP) {
        if (item.GetType() == ItemType::SERVICE && player.GetPeepShowTimeRemaining() > 0.0f) {
            BlitGenericText("Show in progress", buttonLocation, Alignment::TOP_LEFT);
            return;
        }
        RenderButton(buttonLocation, "E", "Buy");
        if (player.GetViewportIndex() == 0) {
            constexpr float hintScale = 0.85f;
            const glm::ivec2 hintLocation = buttonLocation + glm::ivec2(90, 2);
            UIBackEnd::BlitText("[COL=0.62,0.58,0.49]or Cross", style.itemDescriptionFont, hintLocation,
                                Alignment::CENTERED_VERTICAL, hintScale, TextureFilter::LINEAR);
        }
        return;
    }

	if (item.IsEquipable()) {
		RenderButton(buttonLocation, "E", "Equip");
		buttonLocation.y += style.itemButtonLineHeight;
	}

	if (item.IsUsable()) {
		RenderButton(buttonLocation, "U", "Use");
		buttonLocation.y += style.itemButtonLineHeight;
	}

    if (item.IsCombineable()) {
        RenderButton(buttonLocation, "C", "Combine");
        buttonLocation.y += style.itemButtonLineHeight;
    }

    if (true) { // Everything is examinable
        RenderButton(buttonLocation, "F", "Examine");
        buttonLocation.y += style.itemButtonLineHeight;
    }

    if (true) { // Everything is moveable
        RenderButton(buttonLocation, "M", "Move");
        buttonLocation.y += style.itemButtonLineHeight;
    }

    if (item.IsDiscardable()) {
        RenderButton(buttonLocation, "G", "Discard");
        buttonLocation.y += style.itemButtonLineHeight;
    }
}

void InventoryMenu::RenderButton(glm::ivec2 location, const std::string& letter, const std::string& description) {
    Texture* buttonTexture = Hell::ResourceManager::GetTextureByName("inventory_green_button");
    if (!buttonTexture) return;

    int buttonCenterX = location.x + (buttonTexture->GetWidth() * 0.5f);
    int descriptionLeftY = buttonCenterX + 19;

    UIBackEnd::BlitTexture("inventory_green_button", glm::ivec2(buttonCenterX, location.y), Alignment::CENTERED, WHITE, glm::ivec2(-1, -1), TextureFilter::LINEAR);
    UIBackEnd::BlitText("[COL=0.839,0.784,0.635]" + letter, "RobotoCondensed", buttonCenterX, location.y + 2, Alignment::CENTERED, 0.75f, TextureFilter::LINEAR);
    UIBackEnd::BlitText("[COL=0.839,0.784,0.635]" + description, "RobotoCondensed", descriptionLeftY, location.y + 2, Alignment::CENTERED_VERTICAL, 1.0f, TextureFilter::LINEAR);
}

}
