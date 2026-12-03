#include "BossLockTarget.h"

#include "../Player/PlayerRules.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {

void BossLockTarget::Step(HIKARI::ObjectView bossObject, const Boss& boss, Player& player) {
    const HIKARI::GameProjectObjectHandle self = bossObject.GetHandle();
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
