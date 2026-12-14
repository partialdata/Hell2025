#pragma once

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace AStarMap {
    void Rebuild();
    bool IsInBounds(int x, int y);
    bool IsCellObstacle(int x, int y);

    int GetMapWidth();
    int GetMapHeight();
    int GetCellCount();
    uint64_t GetRevision();

    glm::ivec2 GetCellCoordsFromWorldSpacePosition(glm::vec3 position);
    glm::vec3 GetWorldSpacePositionFromCellCoords(glm::ivec2 cellCoords);
    glm::vec3 GetWorldSpaceCellCenter(glm::ivec2 cellCoords);
}
