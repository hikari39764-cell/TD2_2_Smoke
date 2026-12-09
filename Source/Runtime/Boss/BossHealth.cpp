#include "BossHealth.h"
#include "../Common/GameSound.h"

#include <algorithm>
#include <string>

#include "BossHealthBars.h"
#include "BossIntro.h"
#include "BossKasumiStep.h"
#include "BossMath.h"
#include "BossMoveExecutor.h"
#include "BossPhaseShift.h"
#include "BossPose.h"
#include "BossRules.h"
#include "BossSelection.h"
#include "../Combat/Damageable.h"
#include "../Common/GameLog.h"
#include "../Common/SessionMemory.h"
#include "../Final/FinalPhaseRules.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"

namespace Project_TD2_2 {
namespace {

using namespace BossMath;

HIKARI::Vec3 ToGame(Vec3 value) { return {value.x, value.y, value.z}; }

// 気絶：技を打ち切って沈み込み、動けなくなる（飛んでいる斬撃はそのまま）。気絶値がたまった時と、大技が崩れた時。
void EnterStun(Boss& boss) {
    ++boss.stunCount;
    boss.stun = 0.0f;
    BossMoveExecutor::Interrupt(boss);
    BossRules::CancelRequest(boss);
    boss.state = BossState::Stunned;
    boss.stateFrame = 0;
    boss.feedback.breakPending = true;
    GameLog::InfoBounded<160>("Boss", "Stunned tick=%llu count=%d frames=%d",
                              static_cast<unsigned long long>(boss.tick), boss.stunCount, boss.stunFrames);
}

void AddStun(Boss& boss, float amount) {
    if (amount <= 0.0f || boss.state == BossState::Stunned || boss.state == BossState::Dead ||
        (boss.stunLimit > 0 && boss.stunCount >= boss.stunLimit))
        return;
    boss.stun += amount;
    boss.stunHitSeconds = boss.clockSeconds;
    const float threshold = BossRules::GetStunThreshold(boss);
    GameLog::InfoBounded<160>("Boss", "StunGain tick=%llu amount=%.3f stun=%.3f max=%.3f",
                              static_cast<unsigned long long>(boss.tick), static_cast<double>(amount),
                              static_cast<double>(boss.stun), static_cast<double>(threshold));
    if (boss.stun >= threshold) {
        // 技・連段の途中は打ち切らない：満ちた事を覚えて、連段が終わった時にひざまずく（stunInterruptsMove の時は
        // すぐ打ち切る）。
        if (boss.state == BossState::Act && !boss.stunInterruptsMove) {
            boss.stun = threshold;
            if (!boss.stunPending)
                BossLog::Write(("StunPending tick=" + std::to_string(boss.tick)).c_str());
            boss.stunPending = true;
        } else {
            EnterStun(boss);
        }
    }
}

// 崩せる大技：前隙（溜めを含む）の間に表の「崩せる被弾数」だけ当てられたら、技を打ち切って気絶させる。
// 当たりは Damageable が受け付けた命中（無敵で弾かれたものは数えない）。崩れた気絶も気絶の回数に数える。
void CheckBreak(Boss& boss, uint64_t freshHits) {
    if (!boss.breakDuringWindup || freshHits == 0 || boss.state != BossState::Act || boss.phase != BossActPhase::Pre)
        return;
    const BossMove* move = BossRules::GetMove(boss, boss.move);
    if (move == nullptr || move->breakHits <= 0)
        return;
    boss.windupHits += static_cast<int>(std::min<uint64_t>(freshHits, kBossHitMemory));
    if (boss.windupHits < move->breakHits)
        return;
    GameLog::InfoBounded<192>("Boss", "MoveBroken tick=%llu move=%s hits=%d need=%d stateFrame=%d",
                              static_cast<unsigned long long>(boss.tick), move->name.c_str(), boss.windupHits,
                              move->breakHits, boss.stateFrame);
    EnterStun(boss);
}

bool IsRecovering(const Boss& boss) { return boss.state == BossState::Act && boss.phase == BossActPhase::Post; }

// 待機の怯み：技を出していない間に当てた分を数え、idleStaggerHits 発ぶんたまったら、短くのけぞらせる（動けない F を
// 立てる。状態は待機のまま）。技の途中・気絶・演出の間は数えない。怯ませた当たりは、手応えを強める。
void StepIdleStagger(BossFrame& frame, Damageable& health, double delta) {
    Boss& boss = frame.boss;
    if (boss.idleStaggerMeter > 0.0f && boss.clockSeconds - boss.idleStaggerHitSeconds > boss.idleStaggerForgetSeconds)
        boss.idleStaggerMeter = 0.0f;
    const bool open = boss.idleStaggerHits > 0.0f && boss.state == BossState::Idle && !boss.held &&
                      !BossIntroRules::Holding(frame.intro) && !BossRules::IsPhaseShifting(boss) &&
                      boss.lastPhaseNumber < 3;
    // 待機でなくなった（気絶・変わり目の演出など）ら、怯みの残りを持ち越さない。
    if (!open)
        boss.idleStaggerLeft = 0;
    if (!open || !(delta > 0.0))
        return;
    // 怯んでいる間と、怯んだ後しばらくは数えない（待機の間ずっと怯み続けない）。
    if (boss.idleStaggerLeft > 0 || boss.clockSeconds < boss.idleStaggerReadySeconds)
        return;
    boss.idleStaggerMeter += static_cast<float>(delta) / std::max(0.01f, boss.idleStaggerDamage);
    boss.idleStaggerHitSeconds = boss.clockSeconds;
    if (boss.idleStaggerMeter < boss.idleStaggerHits)
        return;
    boss.idleStaggerMeter = 0.0f;
    boss.idleStaggerLeft = std::max(1, boss.idleStaggerFrames);
    boss.idleStaggerReadySeconds = boss.clockSeconds + std::max(0.0f, boss.idleStaggerCooldownSeconds);
    ++boss.idleStaggerCount;
    BossRules::CancelRequest(boss);
    boss.velocity = {};
    health.Boost(boss.idleStaggerPushScale, boss.idleStaggerStopFrames);
    GameLog::InfoBounded<160>("Boss", "IdleStagger tick=%llu count=%u frames=%d",
                              static_cast<unsigned long long>(boss.tick), boss.idleStaggerCount, boss.idleStaggerLeft);
}

void ApplyTestDamage(Boss& boss, Damageable& health) {
    if (boss.testDamageAtFrame >= 0 && boss.testDamageDone < boss.testDamageRepeatCount &&
        static_cast<int64_t>(boss.tick) >=
            static_cast<int64_t>(boss.testDamageAtFrame) +
                static_cast<int64_t>(boss.testDamageDone) * std::max(0, boss.testDamageRepeatFrames)) {
        if (boss.testDamageDone == 0 || boss.testDamageRepeatFrames > 0) {
            const bool accepted = health.Apply(boss.testDamageAmount, ToGame(Forward(boss.yaw)));
            GameLog::InfoBounded<192>("Boss", "TestDamage tick=%llu amount=%.3f accepted=%d health=%.3f",
                                      static_cast<unsigned long long>(boss.tick),
                                      static_cast<double>(boss.testDamageAmount), static_cast<int>(accepted),
                                      static_cast<double>(health.Health()));
        }
        ++boss.testDamageDone;
    }
}

// 確かめ用（FinalPhase.testStartFinal・testPlayerFullHealth）：登場が始まったら 1・2 本目の条をすぐ空にし、変わり目の
// 演出は飛ばして第 3 段階へ入る。プレイヤーの HP を毎 tick 満たす。
void ApplyFinalTests(BossFrame& frame, Damageable& health) {
    constexpr float kEmptyDamage = 100000.0f;
    const FinalPhase* final = frame.final;
    if (final == nullptr)
        return;
    if (final->testPlayerFullHealth && frame.player != nullptr && PlayerRules::IsAlive(*frame.player))
        frame.player->health = frame.player->maxHealth;
    Boss& boss = frame.boss;
    if (!final->testStartFinal || boss.lastPhaseNumber >= 3 ||
        (frame.intro != nullptr && !BossIntroRules::Started(frame.intro)))
        return;
    if (BossPhaseShiftRules::Cinematic(frame.shift)) {
        frame.shift->state.skipRequested = true;
        return;
    }
    if (!health.invulnerable && health.IsAlive())
        health.Apply(kEmptyDamage, ToGame(Forward(boss.yaw)));
}

} // namespace

uint64_t BossHealth::Sync(BossFrame& frame, HIKARI::ObjectView object, Damageable& health) {
    Boss& boss = frame.boss;
    const bool firstSync = !boss.healthBarsReady;
    BossHealthBars::Prepare(boss, frame.shift, health);
    // 負けた後に「第二形態から」「第三形態から」を選んだやり直し（Play の覚え書きの頼みを 1 度だけ読んで消す）。
    // 読むのは場面の始めの 1 度だけ：選んだ tick は、読み直す前の場面のボスもまだ動いているので、そちらに読ませない。
    if (SessionMemory* memory = CurrentSessionMemory(); firstSync && memory != nullptr && memory->restartStage >= 2) {
        const int stage = memory->restartStage;
        memory->restartStage = 0;
        if (stage >= 3 && FinalPhaseRules::Enabled(frame.final)) {
            BossHealthBars::StartAtPhaseThree(boss, health);
            FinalPhaseRules::Begin(boss, *frame.final);
            // 入りの演出は 1 度見ているので、飛ばす入力を押した時と同じ道で済ませる（次の tick に、ボスの体は消え、
            // 大蛇は追跡戦、プレイヤーは雲の上になる）。
            frame.final->state.skipRequested = true;
        } else {
            BossHealthBars::StartAtPhaseTwo(boss, health);
        }
    }
    ApplyTestDamage(boss, health);
    ApplyFinalTests(frame, health);
    // 当てられた回数は技の選び方が覚える（連続攻撃への割り込み、突進系の出やすさ）。前隙の間なら大技が崩れる。
    const uint64_t hits = BossSelection::NoteHits(boss, health.hitCount);
    // 見た目の当たりの揺れへ、命中の向きと威力を渡す（規則は変えない）。
    if (hits > 0) {
        const HIKARI::Vec3 direction = health.LastDirection();
        boss.hitShakeCount += static_cast<uint32_t>(std::min<uint64_t>(hits, kBossHitMemory));
        boss.hitShakeDirection = {direction.x, direction.y, direction.z};
        boss.hitShakeDamage = health.LastRawDamage();
        const HIKARI::Vec3 chest{boss.ground.x, boss.ground.y + BossPose::RootHeight(boss), boss.ground.z};
        GameSound::PlayAt(Se::BossArmorHit, chest);
        GameSound::PlayAt(Se::BossMoan, chest);
    }
    // 累計は条を満たしても戻さない（差分だけを読むので、2 本目を満たした tick も気絶値の基準はずれない）。
    const double base = health.baseDamageTotal;
    const double delta = base - boss.seenBaseDamage;
    boss.seenBaseDamage = base;
    // 1 本目が空になった tick は、崩れも気絶値も数えずに変わり目へ入る（気絶値は 0 に戻る）。変わり目の演出を
    // 始める（打ち切る前の体の高さを記録に書く）。
    const float rootBefore = BossPose::RootHeight(boss);
    if (BossHealthBars::CheckEmptied(boss, frame.shift, health, delta)) {
        BossPhaseShiftRules::Begin(boss, frame.shift, frame.playerCenter, frame.player != nullptr, rootBefore);
    } else {
        CheckBreak(boss, hits);
        // 戻り（後隙）の間に当てた弾は、気絶値が多く入る。
        const bool recovering = IsRecovering(boss);
        if (delta > 0.0)
            AddStun(boss, static_cast<float>(delta) / std::max(0.01f, boss.stunReferenceDamage) * boss.stunPerShot *
                              (recovering ? boss.recoveryStunScale : 1.0f));
    }
    // 待機の怯みは、気絶・変わり目の判定の後で数える（どちらかへ入った tick は、待機でないので数えない）。
    StepIdleStagger(frame, health, delta);
    // しばらく当てないと気絶値が減る。
    if (boss.state != BossState::Stunned && boss.stun > 0.0f &&
        boss.clockSeconds - boss.stunHitSeconds > boss.stunDecayDelaySeconds)
        boss.stun = std::max(0.0f, boss.stun - boss.stunDecayPerSecond * frame.dt);
    // 2 本目が空になった tick：第 3 段階の入りの演出がある時は撃破にせず、第 3 段階へ入る（HP は条の下限で残す）。
    if (frame.final != nullptr &&
        BossHealthBars::CheckFinalEmptied(boss, health, FinalPhaseRules::Enabled(frame.final), delta))
        FinalPhaseRules::Begin(boss, *frame.final);
    if (!health.IsAlive() && boss.state != BossState::Dead) {
        BossMoveExecutor::Interrupt(boss);
        BossRules::CancelRequest(boss);
        boss.state = BossState::Dead;
        boss.stateFrame = 0;
        GameSound::PlayAt(Se::BossArmorFall, {boss.ground.x, boss.ground.y, boss.ground.z});
        GameLog::InfoBounded<128>("Boss", "Defeated tick=%llu object=%llu", static_cast<unsigned long long>(boss.tick),
                                  static_cast<unsigned long long>(object.GetSceneObjectId()));
    }
    // 気絶（ひざまずき）の間と、戻り（後隙）の間は、受ける威力が増える。戻りの当たりは手応えも強める（次の当たりに
    // 効く）。
    const bool inRecovery = IsRecovering(boss);
    health.incomingScale = (boss.state == BossState::Stunned ? boss.stunDamageScale
                            : inRecovery                     ? boss.recoveryDamageScale
                                                             : 1.0f);
    if (inRecovery) {
        health.Boost(boss.recoveryHitPushScale, boss.recoveryHitStopFrames);
        boss.recoveryBoosted = true;
    } else if (boss.recoveryBoosted) {
        health.Boost(1.0f, 0);
        boss.recoveryBoosted = false;
    }
    // 弾をかわす霞歩の跳び始め（kasumiStepGuardFrames）は当たらない。登場の間（構えに収まるまで）と、フェーズの
    // 変わり目の間も当たらない。第 3 段階（体は崖から落ちて大蛇になる）では、もう当たらない。
    const bool shielded = BossKasumiStep::Guarding(boss) || BossIntroRules::Shielded(frame.intro) ||
                          BossRules::IsPhaseShifting(boss) || boss.lastPhaseNumber >= 3;
    if (shielded != boss.shieldApplied) {
        health.invulnerable = shielded;
        boss.shieldApplied = shielded;
    }
    // HUD へ出す値は、この tick の被弾と条の入れ替えを済ませた後に写す（1 本目が空の 0 を出さない。出すと Flow が
    // 撃破と読む）。
    BossHealthBars::Publish(boss, health);
    return hits;
}

bool BossHealth::ResolvePoise(BossFrame& frame) {
    Boss& boss = frame.boss;
    if (boss.state == BossState::Stunned || boss.state == BossState::Dead)
        return false;
    const float threshold = BossRules::GetStunThreshold(boss);
    if (boss.stunPending || boss.stun >= threshold) {
        boss.stunPending = false;
        EnterStun(boss);
        return true;
    }
    if (!(boss.stun >= threshold * boss.poiseFlinchShare) || boss.clockSeconds < boss.flinchReadySeconds)
        return false;
    const int row = BossRules::FindMove(boss, boss.poiseFlinchMove);
    const BossMove* move = BossRules::GetMove(boss, row);
    if (move == nullptr || !move->executable)
        return false;
    boss.flinchReadySeconds = boss.clockSeconds + boss.poiseFlinchCooldownSeconds;
    ++boss.flinchCount;
    GameLog::InfoBounded<160>("Boss", "Flinch tick=%llu stun=%.3f max=%.3f move=%s",
                              static_cast<unsigned long long>(boss.tick), static_cast<double>(boss.stun),
                              static_cast<double>(threshold), move->name.c_str());
    BossRules::CancelRequest(boss);
    BossMoveExecutor::Start(frame, row, 0);
    return true;
}

} // namespace Project_TD2_2
