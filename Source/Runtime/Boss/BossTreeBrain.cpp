#include "BossTreeBrain.h"

#include "BossFrame.h"
#include "BossRules.h"
#include "BossSelection.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {

void BossTreeBrain::Attach() {
    if (nodes_ != nullptr)
        return;
    nodes_ = BossBehaviorNodes::Acquire();
    if (nodes_ == nullptr)
        BossLog::Warn("行動ツリーの節を登録できません（Project.hikari に HIKARI.BehaviorKit が入っているか確かめる）。"
                      "ボスは技を選びません");
}

void BossTreeBrain::OnIdle(BossBrainContext& context) { Think(context, BossBrainMoment::Idle); }

void BossTreeBrain::OnActFinished(BossBrainContext& context) {
    Think(context, BossBrainMoment::ActFinished);
    // 怯み跳びは体勢の判定（BossHealth）が始めるので、表のコンボをつなぐ木の節が走っていない。ここで引く。
    Boss& boss = context.boss;
    const BossMove* current = BossRules::GetMove(boss, BossRules::GetCurrentMove(boss));
    if (boss.requestedMove >= 0 || current == nullptr || current->name != boss.poiseFlinchMove)
        return;
    const float roll = static_cast<float>(((boss.tick * 2654435761ull) >> 7) % 1000ull) / 1000.0f;
    const BossSituation situation{context.phaseNumber, context.healthPercent, context.playerDistance};
    const int next = BossSelection::PickCombo(boss, situation, roll, 0.0f);
    if (next >= 0 && BossRules::RequestMove(boss, next, true))
        GameLog::InfoBounded<128>("Boss", "FlinchCombo tick=%llu to=%s", static_cast<unsigned long long>(boss.tick),
                                  BossRules::GetMove(boss, next)->name.c_str());
}

void BossTreeBrain::OnRecovery(BossBrainContext& context) { Think(context, BossBrainMoment::Recovery); }

void BossTreeBrain::OnWalking(BossBrainContext& context) { Think(context, BossBrainMoment::Walking); }

void BossTreeBrain::Think(BossBrainContext& context, BossBrainMoment moment) {
    if (nodes_ == nullptr)
        return;
    Boss& boss = context.boss;
    BossThought thought{
        boss, moment, {context.phaseNumber, context.healthPercent, context.playerDistance}, context.recoveryDone};
    // 木の中の時間（Wait・Cooldown など）は、前に進めてからの時間で進める（前隙・攻撃中は木を進めないため）。
    const float delta = boss.clockSeconds - boss.brain.thoughtSeconds;
    boss.brain.thoughtSeconds = boss.clockSeconds;
    const auto outcome = nodes_->Think(thought, context.object, delta);
    if (outcome == HIKARI::BEHAVIOR::TickOutcome::Ticked || boss.brain.treeProblemLogged)
        return;
    boss.brain.treeProblemLogged = true;
    if (outcome == HIKARI::BEHAVIOR::TickOutcome::NoTree) {
        BossLog::Write("BrainNoTree ボスの物体に Behavior Tree（Update＝GameCode）が無いので、技を選びません");
        return;
    }
    char reason[256]{};
    nodes_->CopyLastError(reason, sizeof(reason));
    GameLog::InfoBounded<512>(
        "Boss",
        "BrainNotReady tick=%llu 行動ツリーを進められません（木が未設定・部品が止めてある・木に誤りがある）%s%s",
        static_cast<unsigned long long>(boss.tick), reason[0] != '\0' ? "：" : "", reason);
}

} // namespace Project_TD2_2
