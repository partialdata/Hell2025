#include "InventoryMenu.h"

#include "Hell/Audio.h"
#include "Hell/Input.h"
#include "Hell/ResourceManagement/ResourceManager.h"

#include "Unloved/Bible/Bible.h"
#include "Unloved/Inventory/Inventory.h"
#include "Unloved/Player/Player.h"

namespace Unloved {

void InventoryMenu::Open(InventoryState state) {
    if (m_state == InventoryState::EXAMINE_ITEM) m_examineItemMeshNodes.CleanUp();
    m_state = state;
    m_selectedCell = glm::ivec2(0);
}

void InventoryMenu::Close() {
    m_state = InventoryState::CLOSED;
    m_examineItemMeshNodes.CleanUp();
}

const Bible::ItemInfo* InventoryMenu::GetSelectedItemInfo(const Inventory& inventory) const {
    const int index = inventory.GetItemIndexAtCell(m_selectedCell.x, m_selectedCell.y);
    return index < 0 ? nullptr : Bible::GetItemInfoByName(inventory.GetItems()[index].m_name);
}

void InventoryMenu::Update(Inventory& inventory, Player& player, float deltaTime) {
    if (IsClosed()) return;
    if (m_state == InventoryState::EXAMINE_ITEM) {
        UpdateExamineScreen(inventory, player, deltaTime);
        return;
    }

    if (player.PressedAction(PlayerAction::NavigateLeft, true))  StepDirection(inventory, -1, 0);
    if (player.PressedAction(PlayerAction::NavigateRight, true)) StepDirection(inventory, 1, 0);
    if (player.PressedAction(PlayerAction::NavigateUp, true))    StepDirection(inventory, 0, -1);
    if (player.PressedAction(PlayerAction::NavigateDown, true))  StepDirection(inventory, 0, 1);

    const int index = inventory.GetItemIndexAtCell(m_selectedCell.x, m_selectedCell.y);
    const Bible::ItemInfo* item = GetSelectedItemInfo(inventory);
    if (m_state == InventoryState::SHOP) {
        if (player.PressedAction(PlayerAction::MenuConfirm)) {
            if (item) player.PurchaseItem(item->GetName());
            player.ConsumeInteract();
        }
        return;
    }
    if (!item) return;

    if (player.PressedAction(PlayerAction::ExamineItem) && item->GetType() != ItemType::SERVICE) {
        Bible::ConfigureMeshNodesByItem(NO_ID, item->GetItem(), &m_examineItemMeshNodes, false);
        m_state = InventoryState::EXAMINE_ITEM;
        m_examineRotationX = 0.0f;
        m_examineRotationY = 0.0f;
        m_examineZoom = 0.0f;
        Hell::Audio::PlayAudio(AUDIO_SELECT, 1.0f);
        UpdateExamineScreen(inventory, player, 0.0f);
        return;
    }

    const std::string& name = item->GetName();
    if (player.PressedAction(PlayerAction::MenuConfirm) && player.CanUseItem(name)) {
        player.ConsumeInteract();
        player.UseItem(name);
        inventory.RemoveItemByIndex(index);
        player.LeaveShop();
        Hell::Audio::PlayAudio(AUDIO_SELECT, 1.0f);
    }
    else if (player.PressedAction(PlayerAction::DiscardItem) && item->IsDiscardable()) {
        player.DiscardItem(name);
        inventory.RemoveItemByIndex(index);
        player.LeaveShop();
        Hell::Audio::PlayAudio("DiscardItem.wav", 1.5f);
    }
}

void InventoryMenu::UpdateExamineScreen(const Inventory& inventory, Player& player, float deltaTime) {
    const Bible::ItemInfo* itemInfo = GetSelectedItemInfo(inventory);
    if (!itemInfo) return;

    Model* model = Hell::ResourceManager::GetModelByName(itemInfo->GetModelName());
    if (!model) {
        m_examineItemMeshNodes.CleanUp();
        return;
    }

    float rotateSensitivity = 0.25f;
    float zoomSensitivity = 10.0f;
    float verticalRotationLimit = HELL_PI * 0.75f;

    float zoomMinLimit = 1.0f;
    float zoomMaxLimit = itemInfo->m_examineInfo.maxZoom;

    // Rotate
    const PlayerMotionInput& motion = player.GetMotionInput();
    if (player.HoldingAction(PlayerAction::Fire)) {
        m_examineRotationX += motion.mouseDelta.y * deltaTime * rotateSensitivity;
        m_examineRotationY -= motion.mouseDelta.x * deltaTime * rotateSensitivity;
    }
    constexpr float stickRotateSpeed = 2.5f;
    m_examineRotationX += motion.lookStick.y * deltaTime * stickRotateSpeed;
    m_examineRotationY -= motion.lookStick.x * deltaTime * stickRotateSpeed;

    // Zoom
    if (Hell::Input::MouseWheelUp()) {
        m_examineZoom += deltaTime * zoomSensitivity;
    }
    if (Hell::Input::MouseWheelDown()) {
        m_examineZoom -= deltaTime * zoomSensitivity;
    }

    // Clamp vertical rotation
    m_examineRotationX = glm::clamp(m_examineRotationX, -verticalRotationLimit, verticalRotationLimit);

    // Clamp zoom rotation
    m_examineZoom = glm::clamp(m_examineZoom, zoomMinLimit, zoomMaxLimit);

    Transform rotX;
    rotX.rotation.x = m_examineRotationX;

    Transform rotY;
    rotY.rotation.y = m_examineRotationY;

    Transform zoomTransform;
    zoomTransform.scale = glm::vec3(m_examineZoom);

    const glm::vec3 aabbMin = model->GetAABBMin();
    const glm::vec3 aabbMax = model->GetAABBMax();
    const glm::vec3 center = 0.5f * (aabbMin + aabbMax);
    const glm::mat4 centeringMatrix = glm::translate(glm::mat4(1.0f), -center);

    Transform initialTransform;
    initialTransform.position = itemInfo->m_examineInfo.translation;
    initialTransform.rotation = itemInfo->m_examineInfo.rotation;
    initialTransform.scale = itemInfo->m_examineInfo.scale;

    glm::mat4 modelMatrix = rotX.to_mat4() * rotY.to_mat4() * initialTransform.to_mat4() * zoomTransform.to_mat4() * centeringMatrix;

    m_examineItemMeshNodes.Update(modelMatrix);
}

void InventoryMenu::StepDirection(const Inventory& inventory, int dx, int dy) {
    Hell::Audio::PlayAudio(AUDIO_SELECT, 1.0f);

    const glm::ivec2 start = m_selectedCell;
    const int startIndex = inventory.GetItemIndexAtCell(start.x, start.y);
    const glm::ivec2 gridSize(inventory.GetGridCountX(), inventory.GetGridCountY());
    const glm::ivec2 step(dx, dy);
    do {
        m_selectedCell = (m_selectedCell + step + gridSize) % gridSize;
    } while (startIndex >= 0 && m_selectedCell != start &&
             inventory.GetItemIndexAtCell(m_selectedCell.x, m_selectedCell.y) == startIndex);
}

}
