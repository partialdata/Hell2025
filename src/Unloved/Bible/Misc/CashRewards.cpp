#include "Unloved/Bible/Bible.h"

namespace Unloved::Bible {

    constexpr int playerKill = 100;
    constexpr int playerHeadshotKill = 250;
    constexpr int enemyKill = 100;

    int GetPlayerKillCashReward() {
        return playerKill;
    }

    int GetPlayerHeadShotCashReward() {
        return playerHeadshotKill;
    }

    int GetEnemyKillCashReward() {
        return enemyKill;
    }
}
