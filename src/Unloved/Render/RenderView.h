#pragma once

#include "Unloved/Camera/Frustum.h"
#include "Unloved/Render/RendererTypes.h"

#include <optional>
#include <vector>

namespace Unloved {

struct GizmoDrawItem {
    uint32_t meshId;
    glm::mat4 modelMatrix;
    glm::vec4 color;
};

struct RenderView {
    glm::mat4 view{1.0f};
    glm::mat4 projection{1.0f};
    glm::mat4 projectionReverseZ{1.0f};
    glm::mat4 skyboxProjection{1.0f};
    glm::vec2 position{0.0f};
    glm::vec2 size{1.0f};
    Frustum frustum;
    std::optional<Frustum> mirrorFrustum;
    std::optional<glm::vec3> glassSortPosition;
    float fov = 1.0f;
    float orthoSize = 0.0f;
    bool isOrtho = false;
    bool isInShop = false;
    bool blurInventoryBackground = false;
    std::vector<RenderItem> inventoryExamineItems;
    std::vector<RenderItem> pickupHighlightItems;
    std::vector<GizmoDrawItem> gizmoItems;
    glm::vec4 colorTint{1.0f};
    float colorContrast = 1.0f;
    glm::vec4 vignetteColor{0.0f};
    float vignetteIntensity = 0.0f;
    glm::mat4 flashlightProjectionView{1.0f};
    glm::vec4 flashlightDirection{0.0f};
    glm::vec4 flashlightPosition{0.0f};
    float flashlightModifier = 0.0f;
};

}
