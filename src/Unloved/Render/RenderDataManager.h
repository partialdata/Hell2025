#pragma once
#include "Hell/Math/AABB.h"
#include "Unloved/Camera/Frustum.h"
#include "Unloved/Common/Constants.h"
#include "Unloved/Common/Types.h"
#include "Unloved/Objects/Renderables/AnimatedMeshNodes.h"
#include "Unloved/Objects/Renderables/MeshNodes.h"
#include "Unloved/Render/DrawCommandSets.h"
#include "Unloved/Render/RendererTypes.h"
#include "Unloved/Systems/Bullets/Bullet.h"
#include "Hell/UI/UITypes.h"

#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct BloodScreenSpaceDecal;

struct DecalPaintingInfo {
    glm::vec3 rayOrigin;
    glm::vec3 rayDirection;
    int textureArrayIndex = 0;
};

namespace Unloved {
    struct Light;
    struct RenderView;
    struct SpotLight;
}

namespace Unloved::RenderDataManager {
    using namespace Unloved;

    struct SkinnedRenderPose {
        const std::vector<glm::mat4>& boneTransforms;
        const std::map<std::string, float>& morphWeights;
        glm::mat4 modelMatrix;
    };

    struct SkinnedRenderSubmission {
        const AnimatedMeshNodes& meshes;
        const AABB& bounds;
        SkinnedRenderPose currentPose;
        SkinnedRenderPose previousPose;
        bool viewWeapon;
        bool outline;
    };

    struct PointLightShadowData {
        glm::vec4 positionRadius;
        std::array<glm::mat4, 6> projectionViews;
        std::array<Frustum, 6> frustums;
    };

    struct HeightMapBrushPreview {
        glm::vec3 position;
        float radius;
        uint32_t viewportIndex;
    };

    void BeginFrame();
    void Update(float sessionTime);
    void UpdateDrawCommandsUI();

    const std::vector<DrawIndexedIndirectCommand>& GetDrawCommandsUI();
    const std::vector<DrawIndexedIndirectCommand>& GetDrawCommandsUI(UICanvas canvas);

    inline std::vector<glm::mat4> skinningTransforms;

    // Submissions
    void SubmitView(uint32_t viewportIndex, RenderView view);
    void SubmitEditorRenderMode(EditorRenderMode mode);
    void SubmitHeightMapEditor(const std::optional<HeightMapBrushPreview>& preview);
    void SubmitMoonlightDirection(const glm::vec3& direction);
    void SubmitOceanSurfaceHeight(float height);
    void SubmitOceanReadbackPosition(uint32_t viewportIndex, const glm::vec3& position);
    void SubmitPointLight(const Light& light);
    void SubmitSpotLight(const SpotLight& light);
    void SubmitChristmasLights(const std::vector<GPUChristmasLight>& lights);
    void SubmitBloodScreenSpaceDecals(const std::vector<BloodScreenSpaceDecal>& decals);
    void SubmitTerrainChunk(uint32_t meshId, const glm::vec3& boundsMin, const glm::vec3& boundsMax);
    void SubmitSkinnedObject(const SkinnedRenderSubmission& submission);
    void SubmitMeshNodes(const MeshNodes& meshNodes, bool viewWeapon = false);

    void SubmitRenderItem(const RenderItem& renderItem, bool viewWeapon = false);
    void SubmitRenderItems(const std::vector<RenderItem>& renderItems, bool viewWeapon = false);
    void SubmitRenderItemPhysicsShape(const RenderItem& renderItem, bool outline = false);
    void SubmitSpriteSheetRenderItem(const SpriteSheetRenderItem& renderItem);

    // House submissions
    void SubmitRenderItemProcedural(const RenderItem& renderItem);

    void SubmitDecalPaintingInfo(DecalPaintingInfo decalPaintingInfo);

    const std::vector<SkinningJob>& GetSkinningJobs();
    const std::vector<SkinningMorphJob>& GetSkinningMorphJobs();
    const std::vector<SkinningMorphTarget>& GetSkinningMorphTargets();
    const std::vector<SkinningDispatchGroup>& GetSkinningDispatchGroups();
    const std::vector<std::vector<uint32_t>>& GetTransientRayQueryRenderItemGroups();
    const std::vector<uint32_t>& GetProceduralRayQueryRenderItemIndices();
    const std::vector<uint32_t>& GetPersistentRayQueryRenderItemIndices();

    const RendererData& GetRendererData();
    const RenderView* GetSubmittedView(uint32_t viewportIndex);
    std::optional<EditorRenderMode> GetEditorRenderMode();
    bool IsHeightMapEditing();
    const std::optional<HeightMapBrushPreview>& GetHeightMapBrushPreview();
    std::optional<float> GetOceanSurfaceHeight();
    const std::array<glm::vec3, MAX_VIEWPORT_COUNT>& GetOceanReadbackPositions();
    const std::vector<glm::mat4>& GetSkinningTransforms();
    const std::vector<glm::mat4>& GetPreviousSkinningTransforms();
    const std::vector<GPULight>& GetGPULights();
    uint64_t GetPointLightListRevision();
    const PointLightShadowData* GetPointLightShadowData(uint64_t lightId);
    const std::vector<GPUSpotLight>& GetGPUSpotLights();
    const std::vector<GPUChristmasLight>& GetGPUChristmasLights();
    const std::vector<DecalPaintingInfo>& GetDecalPaintingInfo();
    const std::vector<RenderItem>& GetSceneRenderItems();
    const std::vector<uint32_t>& GetDrawRenderItemIndices();
    const std::vector<GlassLightRange>& GetGlassLightRanges();
    const std::vector<uint32_t>& GetGlassLightIndices();
    const std::vector<GlassLightRange>& GetGlassSpotLightRanges();
    const std::vector<uint32_t>& GetGlassSpotLightIndices();
    const std::vector<SpriteSheetRenderItem>& GetSpriteSheetInstanceData();
    const std::vector<uint32_t>& GetCombinedSkinnedRenderItemIndices();
    const std::vector<uint32_t>& GetRenderItemIndicesOutline();
    const std::vector<uint32_t>& GetRenderItemIndicesOutlinePhysicsShapes();
    const std::vector<uint32_t>& GetRenderItemIndicesOutlineProcedural();
    const std::vector<uint32_t>& GetRenderItemIndicesOutlineSkinned();
    const std::vector<uint32_t>& GetRenderItemIndicesPlastic();
    const std::vector<uint32_t>& GetRenderItemIndicesProcedural();
    std::size_t GetRenderItemCount(BlendingMode blendingMode);
    std::size_t GetSkinnedRenderItemCount(BlendingMode blendingMode);
    uint32_t GetRequiredSkinnedVertexCount();

    const std::vector<BloodDecalInstanceData>& GetBloodScreenSpaceDecalInstanceData();
    const std::vector<ViewportData>& GetViewportData();
    const DrawCommandsSet& GetDrawInfoSet();
    const FlashLightShadowMapDrawInfo& GetFlashLightShadowMapDrawInfo();

    const std::vector<RenderItem>& GetNonDeformingSkinnedMeshRenderItemsDepthPeeledTransparent();
}
