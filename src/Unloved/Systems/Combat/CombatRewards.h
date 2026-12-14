#pragma once

#include <cstdint>

namespace Unloved::CombatRewards {
    enum class DefeatType {
        Player,
        PlayerHeadshot,
        Enemy
    };

    void AwardDefeat(uint64_t attackerId, uint64_t defeatedId, DefeatType type);
}
