#include "AStarMap.h"

#include "Hell/Backend/BackEnd.h"
#include "Hell/Physics/Physics.h"
#include "Hell/Profiling/CPUProfiler.h"
#include "Unloved/Systems/Ocean/Ocean.h"

#include <vector>

namespace AStarMap {
    namespace {
        constexpr int MAP_WIDTH = 200;
        constexpr int MAP_HEIGHT = 200;
        constexpr float WORLD_SPACE_SPACING = 0.25f;
        const glm::vec3 WORLD_SPACE_OFFSET(10.0f, 0.0f, 10.0f);

        std::vector<int> g_map;
        uint64_t g_revision = 0;
    }

    void Rebuild() {
        ProfilerCPUZoneFunction();
        g_map.assign(GetCellCount(), 0);
        Hell::Physics::ActivateAllHeightFields();

        const float oceanHeight = Ocean::GetOceanOriginY();
        for (int index = 0; index < GetCellCount(); ++index) {
            const glm::ivec2 cell(index % MAP_WIDTH, index / MAP_WIDTH);
            const glm::vec3 origin = GetWorldSpacePositionFromCellCoords(cell) + glm::vec3(0.0f, 100.0f, 0.0f);
            const PhysXRayResult hit = Hell::Physics::CastPhysXRayStaticEnvironment(origin, glm::vec3(0.0f, -1.0f, 0.0f), 1000.0f);
            g_map[index] = hit.hitFound &&
                           (hit.userData.physicsType != PhysicsType::HEIGHT_FIELD || hit.hitPosition.y < oceanHeight);
        }
        ++g_revision;
    }

    bool IsInBounds(int x, int y) {
        return x >= 0 && y >= 0 && x < MAP_WIDTH && y < MAP_HEIGHT;
    }

    bool IsCellObstacle(int x, int y) {
        if (Hell::BackEnd::GetAPI() == API::VULKAN || g_map.empty() || !IsInBounds(x, y)) {
            return false;
        }

        return g_map[y * MAP_WIDTH + x] != 0;
    }

    glm::ivec2 GetCellCoordsFromWorldSpacePosition(glm::vec3 position) {
        return {
            static_cast<int>((position.x - WORLD_SPACE_OFFSET.x) / WORLD_SPACE_SPACING),
            static_cast<int>((position.z - WORLD_SPACE_OFFSET.z) / WORLD_SPACE_SPACING)
        };
    }

    glm::vec3 GetWorldSpacePositionFromCellCoords(glm::ivec2 cellCoords) {
        return {
            cellCoords.x * WORLD_SPACE_SPACING + WORLD_SPACE_OFFSET.x,
            0.0f,
            cellCoords.y * WORLD_SPACE_SPACING + WORLD_SPACE_OFFSET.z
        };
    }

    glm::vec3 GetWorldSpaceCellCenter(glm::ivec2 cellCoords) {
        const float halfCell = WORLD_SPACE_SPACING * 0.5f;
        return GetWorldSpacePositionFromCellCoords(cellCoords) + glm::vec3(halfCell, 0.0f, halfCell);
    }

    int GetCellCount() { return MAP_WIDTH * MAP_HEIGHT; }
    int GetMapWidth() { return MAP_WIDTH; }
    int GetMapHeight() { return MAP_HEIGHT; }
    uint64_t GetRevision() { return g_revision; }
}
