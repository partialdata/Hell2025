#include "Kangaroo.h"
#include "Hell/Profiling/CPUProfiler.h"
#include "Unloved/Session/Session.h"
#include "Unloved/Systems/Pathfinding/AStarMap.h"

namespace Unloved {
    namespace {
        constexpr float REPLAN_INTERVAL = 0.2f;
        constexpr float STALLED_INTERVAL = 0.4f;
    }

    void Kangaroo::UpdatePathToTarget(float deltaTime) {
        const Player* player = Session::GetLocalPlayerByViewportIndex(0);
        if (!player) {
            ResetPath();
            return;
        }

        const glm::ivec2 start = AStarMap::GetCellCoordsFromWorldSpacePosition(m_position);
        const glm::ivec2 target = AStarMap::GetCellCoordsFromWorldSpacePosition(player->GetCameraPosition());
        if (!AStarMap::IsInBounds(start.x, start.y) || !AStarMap::IsInBounds(target.x, target.y)) {
            ResetPath();
            return;
        }

        const uint64_t revision = AStarMap::GetRevision();
        const bool gridChanged = revision != m_pathGridRevision;
        const bool movedWithoutPath = !HasValidPath() && start != m_pathStart && start != m_pathTarget;
        const bool needsPath = target != m_pathTarget || movedWithoutPath || m_timeWithoutPathProgress >= STALLED_INTERVAL;
        m_timeUntilReplan -= deltaTime;
        if (!gridChanged && (!needsPath || m_timeUntilReplan > 0.0f)) return;

        ProfilerCPUZone("Kangaroo A* search");
        m_pathStart = start;
        m_pathTarget = target;
        m_pathGridRevision = revision;
        m_timeUntilReplan = REPLAN_INTERVAL;
        m_timeWithoutPathProgress = 0.0f;
        m_nextPathCell = 0;
        m_aStar.InitSearch(start.x, start.y, target.x, target.y);
        m_aStar.FindPath();
        SelectPathWaypoint(start);
    }

    void Kangaroo::ResetPath() {
        m_aStar.ClearData();
        m_pathStart = glm::ivec2(-1);
        m_pathTarget = glm::ivec2(-1);
        m_pathGridRevision = 0;
        m_nextPathCell = 0;
        m_timeUntilReplan = 0.0f;
        m_timeWithoutPathProgress = 0.0f;
    }

    void Kangaroo::SelectPathWaypoint(glm::ivec2 from) {
        if (!HasValidPath()) return;

        const auto& path = m_aStar.m_finalPath;
        const Cell* first = path[m_nextPathCell];
        const glm::ivec2 step = glm::ivec2(first->x, first->y) - from;
        // Follow each straight run as one segment and stop at turns.
        while (m_nextPathCell + 1 < path.size()) {
            const Cell* current = path[m_nextPathCell];
            const Cell* next = path[m_nextPathCell + 1];
            if (glm::ivec2(next->x - current->x, next->y - current->y) != step) break;
            ++m_nextPathCell;
        }
    }
}
