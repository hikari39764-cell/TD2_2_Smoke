#include "BossLockTarget.h"

#include "../Player/PlayerRules.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {

void BossLockTarget::Step(HIKARI::ObjectView bossObject, const Boss& boss, Player& player) {
    const HIKARI::GameProjectObjectHandle self = bossObject.GetHandle();
    // 第 3 段階（体は崖から落ちて消える）：ロックから外し、候補にも出さない（ロックの先は追跡戦の側が決める）。
    if (boss.lastPhaseNumber >= 3) {
        if (PlayerRules::GetLockTarget(player).value == self.value)
            PlayerRules::ReleaseLock(player);
        PlayerRules::SetLockCandidates(player, nullptr, 0);
        return;
    }
    // ロック対象を変える入力（Q）：ボス以外をロックしていた時だけ、ボスへ戻す。
    const HIKARI::GameProjectObjectHandle current = PlayerRules::GetLockTarget(player);
    if (PlayerRules::TakeLockSwitch(player) && current.value != 0 && current.value != self.value) {
        PlayerRules::SetLockTarget(player, self);
        GameLog::InfoBounded<160>("Boss", "LockTarget tick=%llu to=boss index=0 targets=1 why=switch",
                                  static_cast<unsigned long long>(boss.tick));
    }
    // ロックしていない時の照準補助へ、今 tick の候補を渡す（毎 tick 作り直す）。
    PlayerRules::SetLockCandidates(player, &self, 1);
    // カメラの見る点の高さ。
    PlayerRules::SetLockTargetShape(player, boss.bodyHalfHeight);
    // 倒れたボスはロックから外す。
    if (PlayerRules::GetLockTarget(player).value == self.value && boss.state == BossState::Dead)
        PlayerRules::ReleaseLock(player);
}

} // namespace Project_TD2_2
