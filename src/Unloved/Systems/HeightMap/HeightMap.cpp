#include "HeightMap.h"

#include "Hell/Logging.h"
#include "Hell/Physics/Physics.h"
#include "Hell/Profiling/CPUProfiler.h"
#include "Hell/ResourceManagement/ResourceManager.h"
#include "Unloved/Common/Constants.h"
#include "Unloved/Maps/Map.h"
#include "Unloved/Maps/MapData.h"
#include "Unloved/Render/Renderer.h"
#include "Unloved/Render/RendererConstants.h"
#include "Unloved/Systems/Map/MapManager.h"
#include "Unloved/Systems/Pathfinding/AStarMap.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <string>

namespace Unloved::HeightMap {

    namespace {
        std::vector<float> g_worldHeightData;
        std::vector<uint32_t> g_worldTerrainControlData;
        uint32_t g_worldTextureWidth = 0;
        uint32_t g_worldTextureHeight = 0;
        std::vector<HeightMapChunk> g_chunks;
        uint32_t g_chunkCountX = 0;
        uint32_t g_chunkCountZ = 0;

        std::vector<Vertex> CreateHeightMapChunkVertices(int chunkX, int chunkZ) {
            std::vector<Vertex> vertices(VERTICES_PER_CHUNK);

            for (int z = 0; z <= HEIGHT_MAP_CHUNK_PIXEL_SIZE; z++) {
                for (int x = 0; x <= HEIGHT_MAP_CHUNK_PIXEL_SIZE; x++) {
                    int vertexIndex = z * (HEIGHT_MAP_CHUNK_PIXEL_SIZE + 1) + x;
                    Vertex& vertex = vertices[vertexIndex];
                    vertex.position = glm::vec3(chunkX * HEIGHT_MAP_CHUNK_PIXEL_SIZE + x, 0.0f, chunkZ * HEIGHT_MAP_CHUNK_PIXEL_SIZE + z);
                    vertex.normal = glm::vec3(0.0f, 1.0f, 0.0f);
                    vertex.tangent = glm::vec3(1.0f, 0.0f, 0.0f);
                }
            }

            return vertices;
        }

        std::vector<uint32_t> CreateHeightMapChunkIndices() {
            std::vector<uint32_t> indices;
            indices.reserve(INDICES_PER_CHUNK);

            for (int z = 0; z < HEIGHT_MAP_CHUNK_PIXEL_SIZE; z++) {
                for (int x = 0; x < HEIGHT_MAP_CHUNK_PIXEL_SIZE; x++) {
                    uint32_t v00 = z * (HEIGHT_MAP_CHUNK_PIXEL_SIZE + 1) + x;
                    uint32_t v10 = v00 + 1;
                    uint32_t v01 = (z + 1) * (HEIGHT_MAP_CHUNK_PIXEL_SIZE + 1) + x;
                    uint32_t v11 = v01 + 1;

                    indices.push_back(v00);
                    indices.push_back(v01);
                    indices.push_back(v10);
                    indices.push_back(v10);
                    indices.push_back(v01);
                    indices.push_back(v11);
                }
            }

            return indices;
        }

        bool RebuildCollision() {
            ProfilerCPUZoneFunction();
            constexpr size_t chunkSize = HEIGHT_MAP_CHUNK_PIXEL_SIZE;
            constexpr size_t samplesPerSide = chunkSize + 1;
            if (g_worldHeightData.size() != static_cast<size_t>(g_worldTextureWidth) * g_worldTextureHeight) {
                Logging::Error() << "Height map dimensions do not match the collision samples\n";
                return false;
            }
            for (const HeightMapChunk& chunk : g_chunks) {
                if (chunk.coord.x < 0 || chunk.coord.z < 0 ||
                    (static_cast<size_t>(chunk.coord.x) + 1) * chunkSize >= g_worldTextureWidth ||
                    (static_cast<size_t>(chunk.coord.z) + 1) * chunkSize >= g_worldTextureHeight) {
                    Logging::Error() << "Height map collision chunk (" << chunk.coord.x << ", " << chunk.coord.z
                                     << ") is outside the world height map\n";
                    return false;
                }
            }

            Hell::Physics::MarkAllHeightFieldsForRemoval();

            std::array<float, samplesPerSide * samplesPerSide> samples;
            const glm::vec3 displacementMargin(TERRAIN_DISPLACEMENT_MAX_OFFSET);
            for (HeightMapChunk& chunk : g_chunks) {
                const size_t baseX = static_cast<size_t>(chunk.coord.x) * chunkSize;
                const size_t baseZ = static_cast<size_t>(chunk.coord.z) * chunkSize;
                float minimumHeight = std::numeric_limits<float>::max();
                float maximumHeight = std::numeric_limits<float>::lowest();

                // Adjacent chunks share their border samples. Keep PhysX's normalized height format.
                for (size_t row = 0; row < samplesPerSide; ++row) {
                    const size_t sourceOffset = (baseZ + row) * g_worldTextureWidth + baseX;
                    for (size_t column = 0; column < samplesPerSide; ++column) {
                        const float normalizedHeight = g_worldHeightData[sourceOffset + column] / HEIGHTMAP_SCALE_Y;
                        samples[row * samplesPerSide + column] = normalizedHeight;
                        const float worldHeight = normalizedHeight * HEIGHTMAP_SCALE_Y;
                        minimumHeight = std::min(minimumHeight, worldHeight);
                        maximumHeight = std::max(maximumHeight, worldHeight);
                    }
                }

                const glm::vec3 minimum(baseX * HEIGHTMAP_SCALE_XZ, minimumHeight, baseZ * HEIGHTMAP_SCALE_XZ);
                const glm::vec3 maximum((baseX + chunkSize) * HEIGHTMAP_SCALE_XZ, maximumHeight, (baseZ + chunkSize) * HEIGHTMAP_SCALE_XZ);
                chunk.aabbMin = minimum - displacementMargin;
                chunk.aabbMax = maximum + displacementMargin;

                Hell::vecXZ worldOffset(minimum.x, minimum.z);
                Hell::Physics::CreateHeightField(worldOffset, samples.data(), HEIGHTMAP_SCALE_Y, HEIGHTMAP_SCALE_XZ, HEIGHTMAP_SCALE_XZ);
            }
            Hell::Physics::RemoveAnyHeightFieldMarkedForRemoval();
            return true;
        }
    }

    void Rebuild(const std::vector<Map>& maps) {
        g_chunkCountX = 0;
        g_chunkCountZ = 0;
        for (const Map& map : maps) {
            const MapData* mapData = MapManager::GetMapDataByIndex(map.m_mapIndex);
            if (!mapData) continue;

            const auto reachX = static_cast<uint32_t>(map.spawnOffsetChunkX + mapData->GetChunkCountX());
            const auto reachZ = static_cast<uint32_t>(map.spawnOffsetChunkZ + mapData->GetChunkCountZ());
            g_chunkCountX = std::max(g_chunkCountX, reachX);
            g_chunkCountZ = std::max(g_chunkCountZ, reachZ);
        }
        UpdateWorldHeightData(maps);

        g_chunks.clear();
        Hell::MeshBuffer& meshBuffer = Hell::ResourceManager::GetMeshBuffer("HeightMapGeometry");
        meshBuffer.Reset();

        const size_t chunkCount = static_cast<size_t>(g_chunkCountX) * g_chunkCountZ;
        g_chunks.reserve(chunkCount);
        if (chunkCount > 0) {
            meshBuffer.PreAllocate(chunkCount * VERTICES_PER_CHUNK, chunkCount * INDICES_PER_CHUNK);
            const std::vector<uint32_t> indices = CreateHeightMapChunkIndices();
            // Keep X as the outer axis so GetChunk can index the dense array directly.
            for (uint32_t x = 0; x < g_chunkCountX; ++x) {
                for (uint32_t z = 0; z < g_chunkCountZ; ++z) {
                    HeightMapChunk& chunk = g_chunks.emplace_back();
                    chunk.coord.x = x;
                    chunk.coord.z = z;
                    chunk.meshId = meshBuffer.AddMesh(CreateHeightMapChunkVertices(x, z), indices,
                        "HeightMapChunk_" + std::to_string(x) + "_" + std::to_string(z));
                }
            }
        }
        RefreshRuntimeData(true, true);
    }

    void UpdateWorldHeightData(const std::vector<Map>& maps) {
        g_worldTextureWidth = g_chunkCountX * HEIGHT_MAP_CHUNK_PIXEL_SIZE + 1;
        g_worldTextureHeight = g_chunkCountZ * HEIGHT_MAP_CHUNK_PIXEL_SIZE + 1;
        g_worldHeightData.assign(static_cast<size_t>(g_worldTextureWidth) * static_cast<size_t>(g_worldTextureHeight), 0.0f);
        g_worldTerrainControlData.assign(static_cast<size_t>(g_worldTextureWidth) * static_cast<size_t>(g_worldTextureHeight), TerrainControl::DEFAULT_VALUE);

        for (const Map& map : maps) {
            const MapData* mapData = MapManager::GetMapDataByIndex(map.m_mapIndex);
            if (!mapData) continue;

            const int32_t offsetX = map.spawnOffsetChunkX * HEIGHT_MAP_CHUNK_PIXEL_SIZE;
            const int32_t offsetZ = map.spawnOffsetChunkZ * HEIGHT_MAP_CHUNK_PIXEL_SIZE;
            const uint32_t sourceWidth = mapData->GetTextureWidth();
            const uint32_t sourceHeight = mapData->GetTextureHeight();
            const std::vector<float>& sourceData = mapData->GetHeightMapData();
            const std::vector<uint32_t>& sourceControlData = mapData->GetTerrainControlData();
            const size_t sourcePixelCount = static_cast<size_t>(sourceWidth) * static_cast<size_t>(sourceHeight);

            if (sourceData.size() < sourcePixelCount) {
                Logging::Error() << "HeightMap::UpdateWorldHeightData() failed coz map '" << mapData->GetFilename() << "' has " << sourceData.size() << " height values but needs " << sourcePixelCount;
                continue;
            }
            if (sourceControlData.size() < sourcePixelCount) {
                Logging::Error() << "HeightMap::UpdateWorldHeightData() failed coz map '" << mapData->GetFilename() << "' has " << sourceControlData.size() << " terrain control values but needs " << sourcePixelCount;
                continue;
            }
            if (offsetX < 0 || offsetZ < 0 || static_cast<uint32_t>(offsetX) + sourceWidth > g_worldTextureWidth || static_cast<uint32_t>(offsetZ) + sourceHeight > g_worldTextureHeight) {
                Logging::Error() << "HeightMap::UpdateWorldHeightData() failed coz map '" << mapData->GetFilename() << "' is outside the world height map";
                continue;
            }

            for (uint32_t row = 0; row < sourceHeight; row++) {
                const size_t sourceOffset = static_cast<size_t>(row) * sourceWidth;
                const size_t destinationOffset = static_cast<size_t>(offsetZ + row) * g_worldTextureWidth + offsetX;
                std::copy_n(sourceData.data() + sourceOffset, sourceWidth, g_worldHeightData.data() + destinationOffset);
                std::copy_n(sourceControlData.data() + sourceOffset, sourceWidth, g_worldTerrainControlData.data() + destinationOffset);
            }
        }

        // Fill the extra world edge used by the chunk meshes
        if (g_worldTextureWidth > 1 && g_worldTextureHeight > 1) {
            for (uint32_t row = 0; row < g_worldTextureHeight - 1; row++) {
                const size_t rowOffset = static_cast<size_t>(row) * g_worldTextureWidth;
                g_worldHeightData[rowOffset + g_worldTextureWidth - 1] = g_worldHeightData[rowOffset + g_worldTextureWidth - 2];
                g_worldTerrainControlData[rowOffset + g_worldTextureWidth - 1] = g_worldTerrainControlData[rowOffset + g_worldTextureWidth - 2];
            }

            const size_t sourceRowOffset = static_cast<size_t>(g_worldTextureHeight - 2) * g_worldTextureWidth;
            const size_t destinationRowOffset = static_cast<size_t>(g_worldTextureHeight - 1) * g_worldTextureWidth;
            std::copy_n(g_worldHeightData.data() + sourceRowOffset, g_worldTextureWidth, g_worldHeightData.data() + destinationRowOffset);
            std::copy_n(g_worldTerrainControlData.data() + sourceRowOffset, g_worldTextureWidth, g_worldTerrainControlData.data() + destinationRowOffset);
        }
    }

    void UpdateTerrainControlData(const std::vector<Map>& maps, const MapData& mapData,
        Hell::ivecXZ minimum, Hell::ivecXZ maximum) {
        const int32_t sourceWidth = mapData.GetTextureWidth();
        const int32_t sourceHeight = mapData.GetTextureHeight();
        const auto& sourceData = mapData.GetTerrainControlData();
        if (sourceWidth <= 0 || sourceHeight <= 0 || g_worldTerrainControlData.empty()) return;
        if (sourceData.size() != static_cast<size_t>(sourceWidth) * sourceHeight) return;

        minimum.x = std::clamp(minimum.x, 0, sourceWidth - 1);
        minimum.z = std::clamp(minimum.z, 0, sourceHeight - 1);
        maximum.x = std::clamp(maximum.x, 0, sourceWidth - 1);
        maximum.z = std::clamp(maximum.z, 0, sourceHeight - 1);
        if (minimum.x > maximum.x || minimum.z > maximum.z) return;

        const int32_t width = maximum.x - minimum.x + 1;
        const int32_t height = maximum.z - minimum.z + 1;
        const int32_t worldWidth = static_cast<int32_t>(g_worldTextureWidth);
        const int32_t worldHeight = static_cast<int32_t>(g_worldTextureHeight);
        for (const Map& map : maps) {
            if (MapManager::GetMapDataByIndex(map.m_mapIndex) != &mapData) continue;

            const int32_t destinationX = map.spawnOffsetChunkX * HEIGHT_MAP_CHUNK_PIXEL_SIZE + minimum.x;
            const int32_t destinationZ = map.spawnOffsetChunkZ * HEIGHT_MAP_CHUNK_PIXEL_SIZE + minimum.z;
            if (destinationX < 0 || destinationZ < 0 ||
                destinationX + width > worldWidth || destinationZ + height > worldHeight) continue;

            // Terrain meshes use one extra sample along the outer edges of the assembled world.
            const bool copyRightEdge = maximum.x == sourceWidth - 1 && destinationX + width == worldWidth - 1;
            const bool copyBottomEdge = maximum.z == sourceHeight - 1 && destinationZ + height == worldHeight - 1;
            const int32_t uploadWidth = width + copyRightEdge;
            const int32_t uploadHeight = height + copyBottomEdge;
            const size_t destinationOffset = static_cast<size_t>(destinationZ) * g_worldTextureWidth + destinationX;

            for (int32_t row = 0; row < height; ++row) {
                const size_t sourceOffset = static_cast<size_t>(minimum.z + row) * sourceWidth + minimum.x;
                uint32_t* destination = g_worldTerrainControlData.data() + destinationOffset + static_cast<size_t>(row) * g_worldTextureWidth;
                std::copy_n(sourceData.data() + sourceOffset, width, destination);
                if (copyRightEdge) destination[width] = destination[width - 1];
            }
            if (copyBottomEdge) {
                uint32_t* lastRow = g_worldTerrainControlData.data() + destinationOffset + static_cast<size_t>(height - 1) * g_worldTextureWidth;
                std::copy_n(lastRow, uploadWidth, lastRow + g_worldTextureWidth);
            }

            Renderer::UploadTerrainControlRegion(destinationX, destinationZ, uploadWidth, uploadHeight, worldWidth,
                std::span<const uint32_t>(g_worldTerrainControlData).subspan(destinationOffset));
        }
    }

    void RefreshRuntimeData(bool uploadWorldHeightData, bool updatePhysics) {
        const bool terrainUpdated = Renderer::RefreshHeightMapGeometry(uploadWorldHeightData);
        if (terrainUpdated && updatePhysics && RebuildCollision()) {
            AStarMap::Rebuild();
        }
    }

    void Clear() {
        g_chunks.clear();
        g_chunkCountX = 0;
        g_chunkCountZ = 0;
        g_worldHeightData.clear();
        g_worldTerrainControlData.clear();
        g_worldTextureWidth = 0;
        g_worldTextureHeight = 0;
        Hell::Physics::MarkAllHeightFieldsForRemoval();
        Hell::ResourceManager::GetMeshBuffer("HeightMapGeometry").Reset();
    }

    std::span<const HeightMapChunk> GetChunks() {
        return g_chunks;
    }

    const HeightMapChunk* GetChunk(int x, int z) {
        if (x < 0 || z < 0 || static_cast<uint32_t>(x) >= g_chunkCountX || static_cast<uint32_t>(z) >= g_chunkCountZ) return nullptr;
        return &g_chunks[static_cast<size_t>(x) * g_chunkCountZ + z];
    }

    uint32_t GetChunkCountX() {
        return g_chunkCountX;
    }

    uint32_t GetChunkCountZ() {
        return g_chunkCountZ;
    }

    float GetWorldSpaceWidth() {
        return static_cast<float>(g_chunkCountX) * HEIGHT_MAP_CHUNK_WORLD_SPACE_SIZE;
    }

    float GetWorldSpaceDepth() {
        return static_cast<float>(g_chunkCountZ) * HEIGHT_MAP_CHUNK_WORLD_SPACE_SIZE;
    }

    std::optional<float> SampleSurfaceHeight(float worldX, float worldZ) {
        if (g_worldTextureWidth < 2 || g_worldTextureHeight < 2 || g_worldHeightData.empty()) {
            return std::nullopt;
        }

        const float x = worldX / HEIGHTMAP_SCALE_XZ;
        const float z = worldZ / HEIGHTMAP_SCALE_XZ;
        if (!(x >= 0.0f && x <= g_worldTextureWidth - 1 && z >= 0.0f && z <= g_worldTextureHeight - 1)) {
            return std::nullopt;
        }

        const uint32_t column = std::min(static_cast<uint32_t>(x), g_worldTextureWidth - 2);
        const uint32_t row = std::min(static_cast<uint32_t>(z), g_worldTextureHeight - 2);
        const size_t index = static_cast<size_t>(row) * g_worldTextureWidth + column;
        const float tx = x - column;
        const float tz = z - row;
        const float h00 = g_worldHeightData[index];
        const float h10 = g_worldHeightData[index + 1];
        const float h01 = g_worldHeightData[index + g_worldTextureWidth];
        const float h11 = g_worldHeightData[index + g_worldTextureWidth + 1];

        // Match the terrain mesh's diagonal between the v10 and v01 corners.
        if (tx + tz <= 1.0f) return h00 + tx * (h10 - h00) + tz * (h01 - h00);
        return h11 + (1.0f - tx) * (h01 - h11) + (1.0f - tz) * (h10 - h11);
    }

    const std::vector<float>& GetWorldHeightData() {
        return g_worldHeightData;
    }

    const std::vector<uint32_t>& GetWorldTerrainControlData() {
        return g_worldTerrainControlData;
    }

    uint32_t GetWorldTextureWidth() {
        return g_worldTextureWidth;
    }

    uint32_t GetWorldTextureHeight() {
        return g_worldTextureHeight;
    }
}
