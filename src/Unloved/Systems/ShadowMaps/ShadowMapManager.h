#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>

struct ShadowMapInfo {
    uint64_t lightId = 0;
    int32_t shadowMapIndex = -1;
    uint8_t faceMask = 0x3f;

    bool IncludesFace(uint32_t faceIndex) const { return (faceMask & (1u << faceIndex)) != 0; }
};

constexpr uint32_t SHADOW_MAP_HI_RES_MAX_COUNT = 5;
constexpr int32_t SHADOW_MAP_HI_RES_RESOLUTION = 1024;

constexpr uint32_t SHADOW_MAP_LOW_RES_MAX_COUNT = 15;
constexpr int32_t SHADOW_MAP_LOW_RES_RESOLUTION = 512;

namespace Unloved::ShadowMapManager {
    void BeginFrame();
    void Update();

    int32_t GetHiResShadowMapIndex(uint64_t lightId);
    int32_t GetLowResShadowMapIndex(uint64_t lightId);
    bool StaticCacheEnabled();

    inline uint32_t GetShadowMapHiResMaxCount()   { return SHADOW_MAP_HI_RES_MAX_COUNT; }
    inline uint32_t GetShadowMapLowResMaxCount()  { return SHADOW_MAP_LOW_RES_MAX_COUNT; }
    inline int32_t GetShadowMapHiResResolution()  { return SHADOW_MAP_HI_RES_RESOLUTION; }
    inline int32_t GetShadowMapLowResResolution() { return SHADOW_MAP_LOW_RES_RESOLUTION; }

    const std::vector<ShadowMapInfo>& GetStaticDirtyHiResShadowMaps();
    const std::vector<ShadowMapInfo>& GetStaticDirtyLowResShadowMaps();
    const std::vector<ShadowMapInfo>& GetCompositeDirtyHiResShadowMaps();
    const std::vector<ShadowMapInfo>& GetCompositeDirtyLowResShadowMaps();
}
