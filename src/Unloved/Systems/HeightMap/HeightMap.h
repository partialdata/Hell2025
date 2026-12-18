#pragma once

#include "Hell/Math/VecXZ.h"

#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Unloved {
    struct Map;
    struct MapData;

    struct HeightMapChunk {
        Hell::ivecXZ coord;
        uint32_t meshId = 0;
        glm::vec3 aabbMin{0.0f};
        glm::vec3 aabbMax{0.0f};
    };

    namespace HeightMap {
        void Rebuild(const std::vector<Map>& maps);
        void UpdateWorldHeightData(const std::vector<Map>& maps);
        void UpdateTerrainControlData(const std::vector<Map>& maps, const MapData& mapData,
            Hell::ivecXZ minimum, Hell::ivecXZ maximum);
        void RefreshRuntimeData(bool uploadWorldHeightData, bool updatePhysics);
        void Clear();

        std::span<const HeightMapChunk> GetChunks();
        const HeightMapChunk* GetChunk(int x, int z);
        uint32_t GetChunkCountX();
        uint32_t GetChunkCountZ();
        float GetWorldSpaceWidth();
        float GetWorldSpaceDepth();
        std::optional<float> SampleSurfaceHeight(float worldX, float worldZ);

        const std::vector<float>& GetWorldHeightData();
        const std::vector<uint32_t>& GetWorldTerrainControlData();
        uint32_t GetWorldTextureWidth();
        uint32_t GetWorldTextureHeight();
    }
}
