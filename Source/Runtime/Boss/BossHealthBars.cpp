#include "BossHealthBars.h"

#include <algorithm>

#include "BossMoveExecutor.h"
#include "BossPhaseShift.h"
#include "BossRules.h"
#include "../Combat/Damageable.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {

// 条の値の下限（0 にすると最大 HP が 0 になり、Flow が撃破と読む）。
constexpr float kMinBarHealth = 1.0f;

// 条の値。項目が 0 の時は、シーンで決めたボス全体の HP（Damageable の最大 HP）を割合で分ける。
float BarHealth(const Boss& boss, int phase) {
    const float set = phase >= 2 ? boss.phaseTwoHealth : boss.phaseOneHealth;
    if (set > 0.0f)
        return std::max(kMinBarHealth, set);
    const float share = std::clamp(boss.phaseOneShare, 0.05f, 0.95f);
    return std::max(kMinBarHealth, boss.authoredHealth * (phase >= 2 ? 1.0f - share : share));
}

} // namespace

void BossHealthBars::Prepare(Boss& boss, const BossPhaseShift* shift, Damageable& health) {
    if (boss.healthBarsReady)
        return;
    boss.healthBarsReady = true;
    boss.authoredHealth = health.maxHealth;
    // 先に初期化されていた（ボスより先に当たった）時も、1 本目の値を超えないようにする。
    health.SetMaxHealth(BarHealth(boss, 1));
    boss.lastPhaseNumber = 1;
    boss.phaseShiftLeft = 0;
    boss.phaseStartSeconds = boss.clockSeconds;
    GameLog::InfoBounded<160>("Boss", "HealthBars tick=%llu first=%.3f second=%.3f shiftFrames=%d",
                              static_cast<unsigned long long>(boss.tick), static_cast<double>(BarHealth(boss, 1)),
                              static_cast<double>(BarHealth(boss, 2)), BossPhaseShiftRules::TotalFrames(boss, shift));
}

void BossHealthBars::StartAtPhaseTwo(Boss& boss, Damageable& health) {
    boss.lastPhaseNumber = 2;
    boss.phaseShiftLeft = 0;
    boss.phaseTwoLookPending = false;
    boss.phaseStartSeconds = boss.clockSeconds;
    health.Refill(BarHealth(boss, 2));
    GameLog::InfoBounded<160>("Boss", "StartAtPhaseTwo tick=%llu health=%.3f max=%.3f",
                              static_cast<unsigned long long>(boss.tick), static_cast<double>(health.Health()),
                              static_cast<double>(health.maxHealth));
}

void BossHealthBars::StartAtPhaseThree(Boss& boss, Damageable& health) {
    boss.lastPhaseNumber = 3;
    boss.phaseShiftLeft = 0;
    boss.phaseTwoLookPending = false;
    boss.phaseStartSeconds = boss.clockSeconds;
    health.Refill(kMinBarHealth);
    GameLog::InfoBounded<160>("Boss", "StartAtPhaseThree tick=%llu health=%.3f",
                              static_cast<unsigned long long>(boss.tick), static_cast<double>(health.Health()));
}

void BossHealthBars::Step(Boss& boss) {
    if (boss.phaseShiftLeft <= 0 || --boss.phaseShiftLeft > 0)
        return;
    GameLog::InfoBounded<128>("Boss", "PhaseShiftEnd tick=%llu phase=%d state=%d",
                              static_cast<unsigned long long>(boss.tick), boss.lastPhaseNumber,
                              static_cast<int>(boss.state));
}

bool BossHealthBars::CheckEmptied(Boss& boss, const BossPhaseShift* shift, Damageable& health, double rawDamage) {
    if (boss.lastPhaseNumber >= 2 || health.IsAlive() || boss.state == BossState::Dead)
        return false;
    // いまの技を打ち切って待機へ（気絶の入り方と同じ打ち切り。跳躍の体はその場で地面へ戻る）。
    // 変わり目の間は待機のまま技を頼まない（StepState）。
    // 飛んでいる剣気は残す。命中する直前に、放った刃が急に消えないようにする。
    BossMoveExecutor::Interrupt(boss);
    BossRules::CancelRequest(boss);
    BossMoveExecutor::EnterIdle(boss);
    // 気絶値は 0 に戻す（変わり目の後、溜まっていた分でいきなりひざまずかない）。
    boss.stun = 0.0f;
    boss.stunPending = false;
    const float before = boss.shownHealth;
    boss.lastPhaseNumber = 2;
    boss.phaseShiftLeft = std::max(1, BossPhaseShiftRules::TotalFrames(boss, shift));
    boss.phaseStartSeconds = boss.clockSeconds;
    // 2 本目を満たす。余ったダメージは持ち越さない（Damageable は 0 で止めているので、そのまま満たせばよい）。
    health.Refill(BarHealth(boss, 2));
    GameLog::InfoBounded<256>("Boss",
                              "PhaseChange tick=%llu phase=2 before=%.3f damage=%.3f lastHit=%.3f health=%.3f max=%.3f "
                              "shiftFrames=%d",
                              static_cast<unsigned long long>(boss.tick), static_cast<double>(before), rawDamage,
                              static_cast<double>(health.LastDamage()), static_cast<double>(health.Health()),
                              static_cast<double>(health.maxHealth), boss.phaseShiftLeft);
    return true;
}

bool BossHealthBars::CheckFinalEmptied(Boss& boss, Damageable& health, bool finalEnabled, double rawDamage) {
    if (!finalEnabled || boss.lastPhaseNumber != 2 || health.IsAlive() || boss.state == BossState::Dead)
        return false;
    BossMoveExecutor::Interrupt(boss);
    BossRules::CancelRequest(boss);
    BossMoveExecutor::EnterIdle(boss);
    boss.stun = 0.0f;
    boss.stunPending = false;
    boss.lastPhaseNumber = 3;
    boss.phaseShiftLeft = 0;
    boss.phaseStartSeconds = boss.clockSeconds;
    health.Refill(kMinBarHealth);
    GameLog::InfoBounded<200>("Boss", "PhaseChange tick=%llu phase=3 damage=%.3f lastHit=%.3f health=%.3f",
                              static_cast<unsigned long long>(boss.tick), rawDamage,
                              static_cast<double>(health.LastDamage()), static_cast<double>(health.Health()));
    return true;
}

double BossHealthBars::TotalPercent(const Boss& boss, const Damageable& health) {
    const double first = BarHealth(boss, 1);
    const double second = BarHealth(boss, 2);
    const double left = static_cast<double>(health.Health()) + (boss.lastPhaseNumber >= 2 ? 0.0 : second);
    // 先に 100 を掛ける（既定の 4 : 6 なら 2 本目が満ちた時がちょうど 60 % になり、「HP60%以下」
    // が 2 本目から成り立つ）。
    return left * 100.0 / (first + second);
}

void BossHealthBars::Publish(Boss& boss, const Damageable& health) {
    boss.shownHealth = health.Health();
    boss.shownMaxHealth = health.maxHealth;
    boss.shownPhase = boss.lastPhaseNumber;
    boss.shownPhaseSeconds = std::max(0.0f, boss.clockSeconds - boss.phaseStartSeconds);
}

} // namespace Project_TD2_2
