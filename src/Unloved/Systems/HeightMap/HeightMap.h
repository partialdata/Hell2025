#pragma once

#include <cstdint>
#include <vector>

namespace Unloved::HeightMap {
    void BuildWorldHeightData(uint32_t chunkCountX, uint32_t chunkCountZ);
    void RefreshRuntimeData(bool uploadWorldHeightData, bool updatePhysics);
    void Clear();

    const std::vector<float>& GetWorldHeightData();
    const std::vector<uint32_t>& GetWorldTerrainControlData();
    uint32_t GetWorldTextureWidth();
    uint32_t GetWorldTextureHeight();
}
