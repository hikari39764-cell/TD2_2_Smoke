#include "BossSpecialMoves.h"
#include "../Common/GameSound.h"

#include <algorithm>
#include <cmath>

#include "BossBurnMarks.h"
#include "BossKasumiStep.h"
#include "BossMath.h"
#include "BossMoveExecutor.h"
#include "BossWaves.h"
#include "../Common/FieldValues.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {

using namespace BossMath;

// 回転斬りの刀の当たりを、前の tick の刀からいまの刀までを何か所に分けて見るか（速く回るので体を飛び越えないように）。
constexpr int kSpinSweepSteps = 6;
// 跳躍の後隙：最初の 1/3 で降りきる（試作 3.6 × (1 − 後隙の進み × 3)）。
constexpr float kJumpLandSpeed = 3.0f;

// クリップの範囲爆発：当たりの窓の始めから、輪を放つ（振りの進みが spinRingShare を過ぎる）までの F。
int RingReleaseOffset(const Boss& boss, int length) {
    const int span = std::max(1, length);
    for (int t = 0; t <= span; ++t) {
        if (BossPose::SwingShare(boss, t, span) >= boss.spinRingShare)
            return t;
    }
    return span;
}

// 次の輪を放つまでの残りの F（無ければ -1）。クリップの技だけ（当たりの窓が区間の表で決まっている）。前隙の間は、前隙の
// 残りと最初の窓まで。攻撃中は、まだ輪を出していない次の窓まで。溜めの揺らぎで止まっている間は進まない。
int FramesToRing(const Boss& boss, const BossMove& move) {
    if (!BossAnimBody::ClipMove(boss, move))
        return -1;
    const bool pre = boss.phase == BossActPhase::Pre;
    const int now = pre ? 0 : boss.stateFrame;
    int accumulated = pre ? std::max(0, move.pre - boss.stateFrame) : 0;
    int hitIndex = 0;
    for (const BossSegment& segment : move.segments) {
        if (segment.hit) {
            const int release = accumulated + RingReleaseOffset(boss, segment.length);
            if ((pre || hitIndex != boss.spinRingHit) && release >= now)
                return release - now;
            ++hitIndex;
        }
        accumulated += segment.length;
    }
    return -1;
}

// 範囲爆発の跳び込み：輪を放つ（叩きつける）burstLeapFrames F 前（2 回目からは burstLeapFramesLater F 前）に飛び上がる。初めの burstLeapRiseShare の間は
// （溜め）その場で真上へ上がり、頂上で止まる。残りの間に、降り始めた時のプレイヤーの所（burstLeapStop m 手前、
// burstLeapMax m まで）へ加速しながら降り、輪を放つ tick（ringCountdown が 0）に着地する。着地した所で SpinAct が
// 輪を放つ。輪ごと（二連撃なら 2 回）に跳ぶ。跳んでいる間は向きをプレイヤーへ寄せる。
// 降り始めた時のプレイヤーの所（着地点）。
Vec3 BurstDropTarget(BossFrame& frame) {
    Boss& boss = frame.boss;
    Vec3 to = boss.ground;
    if (frame.player != nullptr) {
        const Vec3 offset = Sub(PlayerGround(frame), boss.ground);
        const float length = std::clamp(FlatLength(offset) - boss.burstLeapStop, 0.0f, boss.burstLeapMax);
        to = Add(boss.ground, Mul(FlatNormalize(offset, Forward(boss.yaw)), length));
    }
    BossMoveExecutor::ClampToArena(boss, to);
    return to;
}

void BurstLeap(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    const int left = boss.ringCountdown;
    if (!boss.burstLeap || !BossAnimBody::ClipMove(boss, move) || left < 0)
        return;
    if (!boss.dashStarted) {
        // 次に放つ輪が 1 回目か（spinRingHit は放った輪の番号）。2 回目からはモーションに合わせて早く跳ぶ。
        const int frames = boss.spinRingHit < 0 ? boss.burstLeapFrames : boss.burstLeapFramesLater;
        if (left <= 0 || left > frames)
            return;
        boss.dashStarted = true;
        boss.burstDropAimed = false;
        boss.leapTotal = left;
        boss.dashFrom = boss.ground;
        boss.dashTo = boss.ground;
        GameLog::InfoBounded<160>("Boss", "BurstLeap tick=%llu frames=%d", static_cast<unsigned long long>(boss.tick),
                                  left);
    }
    // 上がる長さ (F)。少なくとも 1 F は降りる。
    const int total = std::max(1, boss.leapTotal);
    const int rise =
        std::clamp(static_cast<int>(std::lround(boss.burstLeapRiseShare * static_cast<float>(total))), 0, total - 1);
    const int elapsed = total - std::max(0, left);
    if (elapsed < rise) {
        // 溜め：その場で真上へ。頂上で上がる速さが 0 になる。
        const float u = static_cast<float>(elapsed) / static_cast<float>(std::max(1, rise));
        boss.ground = boss.dashFrom;
        boss.height = boss.burstLeapHeight * EaseOut(u);
    } else {
        if (!boss.burstDropAimed) {
            boss.burstDropAimed = true;
            boss.dashTo = BurstDropTarget(frame);
            GameLog::InfoBounded<160>("Boss", "BurstDrop tick=%llu frames=%d distance=%.3f",
                                      static_cast<unsigned long long>(boss.tick), total - elapsed,
                                      static_cast<double>(FlatLength(Sub(boss.dashTo, boss.dashFrom))));
        }
        // 放つ：着地点へ。高さは落ちるように加速し、横はなめらかに動き出して止まる（最後は上から降りる）。
        const float u = static_cast<float>(elapsed - rise) / static_cast<float>(std::max(1, total - rise));
        boss.ground = Lerp(boss.dashFrom, boss.dashTo, Smooth(u));
        boss.height = boss.burstLeapHeight * (1.0f - u * u);
    }
    BossMoveExecutor::FaceRate(frame, boss.preTurnRate);
    if (left <= 0) {
        boss.dashStarted = false;
        boss.burstDropAimed = false;
        boss.ground = boss.dashTo;
        boss.height = 0.0f;
        GameSound::PlayAt(Se::BossHeavyBodyfall, {boss.dashTo.x, boss.dashTo.y, boss.dashTo.z});
    }
}

// 範囲爆発の跳び込みの着地：着地した瞬間に、半径（表の判定サイズ。輪の最大の半径と同じ）の円の中にいるプレイヤーへ
// 1 回だけ当てる。広がる霞の輪は見た目だけにする（縁が通る時には当てない）。避けるには、跳んだのを見て円の外へ
// 離れるか、着地の瞬間に転がる。
void SlamHit(BossFrame& frame, const BossMove& move, int hitIndex, uint64_t ringId) {
    Boss& boss = frame.boss;
    for (auto& wave : boss.waves) {
        if (wave.active && wave.id == ringId)
            wave.done = true;
    }
    if (frame.player == nullptr)
        return;
    const BossStrikeData& strike = BossMoveTable::Strike(move, hitIndex);
    const Vec3 offset = Sub(PlayerGround(frame), boss.ground);
    const float radius = std::max(strike.size, boss.kickRingStartRadius) + boss.playerHitRadius;
    if (FlatLength(offset) <= radius)
        BossWaves::HitPlayer(frame, strike.damage, offset, strike.blow, boss.move, hitIndex, "slam", boss.bladeLit);
}

// 回転斬り：捻り込んだ所から振りの速さの曲線で一気に回り（刀は横なぎの型で払う）、回りの進みが
// spinRingShare を過ぎた所で霞の輪を出す。刀そのものの当たり（1 回だけ）も見る。
void SpinAct(BossFrame& frame, const BossMove& move, const BossSegmentProgress& g) {
    Boss& boss = frame.boss;
    const float coil = boss.spinCoilDegrees * kRadiansPerDegree;
    const float share = g.hit ? BossPose::SwingShare(boss, g.tIn, g.swingLength) : 1.0f;
    // クリップの技：回転も沈みもクリップが演じるので、規則の体は回さない（骨格の体は回らず、技の終わりに
    // 向きが回転ぶん飛ぶ）。輪は当たりの窓ごとに 1 つ（叩きつけごとに広がる）。
    const bool clip = BossAnimBody::ClipMove(boss, move);
    boss.spin = clip ? 0.0f : Lerp(-coil, boss.spinTurns * 2.0f * kPi, share);
    const bool ringDue = clip ? g.hit && g.hitIndex != boss.spinRingHit && share >= boss.spinRingShare
                              : !boss.spinRingOut && share >= boss.spinRingShare;
    if (ringDue) {
        boss.spinRingOut = true;
        boss.spinRingHit = g.hitIndex;
        const uint64_t ring = BossWaves::SpawnRing(frame, boss.move, 0, boss.ground);
        if (clip && boss.burstLeap)
            SlamHit(frame, move, g.hitIndex, ring);
        // 叩きつけの爆発：エフェクトがあるシーンでは、叩きつけの爆発を出して足元の霧を押す。無ければ
        // 今までの小さな爆ぜ。
        const bool burst = !!boss.burstEffect.IsSet() || !!boss.burstMistEffect.IsSet();
        boss.feedback.burstPending = burst;
        boss.feedback.burstScale = 1.0f;
        GameSound::PlayAt(Se::BossSmokeBurst, {boss.ground.x, boss.ground.y, boss.ground.z});
        BossWaves::AddBlast(boss, {.pushPending = burst,
                                   .effectPending = true,
                                   .fire = boss.bladeLit,
                                   .burst = burst,
                                   .atHand = true,
                                   .burstScale = boss.burstScale,
                                   .scale = boss.ringBurstScale,
                                   .position = {boss.ground.x, boss.ground.y + boss.ringHeight, boss.ground.z}});
    }
    if (!g.hit || g.segment < 0 || static_cast<size_t>(g.segment) >= boss.swings.size())
        return;
    BossSwing& swing = boss.swings[static_cast<size_t>(g.segment)];
    const BossSwordPoints sword = BossPose::SwordPoints(boss, BossPose::Target(boss));
    if (swing.samples > 0 && !swing.done) {
        bool touched = false;
        for (int k = 1; k <= kSpinSweepSteps && !touched; ++k) {
            const float u = static_cast<float>(k) / static_cast<float>(kSpinSweepSteps);
            touched = BossWaves::Touches(frame, Lerp(swing.lastBase, sword.base, u),
                                         Lerp(swing.lastOuter, sword.outer, u), boss.thickness);
        }
        if (touched) {
            const BossStrikeData& strike = BossMoveTable::Strike(move, g.hitIndex);
            BossWaves::HitPlayer(frame, strike.damage, Sub(PlayerGround(frame), boss.ground), strike.blow, boss.move,
                                 g.hitIndex, "sword", boss.bladeLit);
            swing.done = true;
        }
    }
    swing.lastBase = sword.base;
    swing.lastOuter = sword.outer;
    ++swing.samples;
}

} // namespace

void BossSpecialMoves::Pre(BossFrame& frame, const BossMove& move, float progress) {
    Boss& boss = frame.boss;
    switch (move.type) {
    case BossMoveType::Jump: {
        const float share = std::clamp(boss.jumpCrouchShare, 0.0f, 0.95f);
        const float lift = progress < share ? 0.0f : (progress - share) / (1.0f - share);
        boss.height = boss.jumpHeight * EaseOut(lift);
        break;
    }
    case BossMoveType::Kick: {
        boss.ringCountdown = FramesToRing(boss, move);
        BurstLeap(frame, move);
        // 回転斬り：刀を引きながら体を逆へ捻り込み、沈んで溜める（溜めの揺らぎで止まっている間もそのまま）。
        if (BossAnimBody::ClipMove(boss, move))
            break;
        boss.spin = -boss.spinCoilDegrees * kRadiansPerDegree *
                    Smooth(Share(boss.stateFrame, std::max(1, std::min(boss.spinCoilFrames, move.pre))));
        break;
    }
    default: break;
    }
}

void BossSpecialMoves::Act(BossFrame& frame, const BossMove& move, const BossSegmentProgress& g, float progress) {
    switch (move.type) {
    case BossMoveType::Kick:
        frame.boss.ringCountdown = FramesToRing(frame.boss, move);
        BurstLeap(frame, move);
        SpinAct(frame, move, g);
        frame.boss.ringCountdown = FramesToRing(frame.boss, move);
        break;
    case BossMoveType::KasumiStep: BossKasumiStep::Act(frame, progress); break;
    default: break;
    }
}

void BossSpecialMoves::Post(Boss& boss, const BossMove& move, float progress) {
    // 貫通の型は、後隙にもまだ駆けていて体を回している（回しは BossPierce が駆け終えた時に向きへ移す）。
    if (move.type != BossMoveType::Pierce)
        boss.spin = 0.0f;
    boss.ringCountdown = -1;
    switch (move.type) {
    case BossMoveType::Jump: boss.height = boss.jumpHeight * std::max(0.0f, 1.0f - progress * kJumpLandSpeed); break;
    case BossMoveType::KasumiStep: BossKasumiStep::Post(boss); break;
    default: break;
    }
}

} // namespace Project_TD2_2
