#include "BossLockTarget.h"

#include "../Player/PlayerRules.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Final/FinalPhaseRules.h"
#include "../Final/SerpentArena.h"

namespace Project_TD2_2 {
namespace {

// 島の上の戦いの大蛇（HP が残っていて、外周を回っている物）。いなければ値 0。
HIKARI::GameProjectObjectHandle FightingSerpent(HIKARI::ObjectView bossObject) {
    HIKARI::GameProjectObjectHandle found{};
    if (!FinalPhaseRules::Fighting(ComponentLookup::GameOnObject<FinalPhase>(bossObject)))
        return found;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView object, Serpent& serpent) {
        if (found.value == 0 && serpent.state.mode == SerpentMode::Arena && !SerpentArena::Defeated(serpent))
            found = object.GetHandle();
    });
    return found;
}

} // namespace

void BossLockTarget::Step(HIKARI::ObjectView bossObject, const Boss& boss, Player& player) {
    const HIKARI::GameProjectObjectHandle self = bossObject.GetHandle();
    // 第 3 段階の島の上の戦い：的は大蛇の頭（大蛇の物体は頭の所に置かれる）。ロックの入れ切りはプレイヤーのロック
    // 対象の設定（ボスの物体）で入るので、ボスに入ったらすぐ大蛇へ向け直す。
    if (boss.lastPhaseNumber >= 3) {
        const HIKARI::GameProjectObjectHandle serpent = FightingSerpent(bossObject);
        if (serpent.value != 0) {
            if (PlayerRules::GetLockTarget(player).value == self.value) {
                PlayerRules::SetLockTarget(player, serpent);
                GameLog::InfoBounded<128>("Boss", "LockTarget tick=%llu to=serpent why=fight",
                                          static_cast<unsigned long long>(boss.tick));
            }
            (void)PlayerRules::TakeLockSwitch(player);
            PlayerRules::SetLockCandidates(player, &serpent, 1);
            PlayerRules::SetLockTargetShape(player, 0.0f);
            return;
        }
    }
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
