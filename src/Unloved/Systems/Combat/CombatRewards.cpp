#include "CombatRewards.h"

#include "Unloved/Bible/Bible.h"
#include "Unloved/Session/Session.h"

namespace Unloved::CombatRewards {
    void AwardDefeat(uint64_t attackerId, uint64_t defeatedId, DefeatType type) {
        if (attackerId == 0 || attackerId == defeatedId) return;

        Player* attacker = Session::GetPlayerById(attackerId);
        if (!attacker) return;

        switch (type) {
            case DefeatType::Player:
                attacker->RecordKill(Bible::GetPlayerKillCashReward());
                break;
            case DefeatType::PlayerHeadshot:
                attacker->RecordKill(Bible::GetPlayerHeadShotCashReward());
                break;
            case DefeatType::Enemy:
                if (Session::GetGameMode() == GameMode::CAMPAIGN) {
                    attacker->RecordKill(Bible::GetEnemyKillCashReward());
                }
                break;
        }
    }
}
