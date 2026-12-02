#include "BossFireOrb.h"

#include <algorithm>
#include <cmath>

#include "BossBurnMarks.h"
#include "BossMath.h"
#include "BossMoveExecutor.h"
#include "BossMoveExecutorInternal.h"
#include "BossPose.h"
#include "BossRules.h"
#include "BossWaves.h"
#include "../BossBody/BossAnimBody.h"
#include "../Burn/BurnField.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {
using namespace BossMath;
using namespace BossMoveExecutorDetail;

// 技を始めてからの F で、index 番目（0 から）の当たりの窓が始まる F と、その長さ。無ければ false。
bool Window(const BossMove& move, int index, int& start, int& length) {
    int at = move.pre, k = 0;
    for (const BossSegment& segment : move.segments) {
        if (segment.hit) {
            if (k == index) {
                start = at;
                length = segment.length;
                return true;
            }
            ++k;
        }
        at += segment.length;
    }
    return false;
}

// 当たりの窓の数（区間の表で窓を替えた行は、表の攻撃中から数えた move.hitCount と違うことがあるので数え直す）。
int HitWindows(const BossMove& move) {
    int count = 0;
    for (const BossSegment& segment : move.segments)
        count += segment.hit ? 1 : 0;
    return count;
}

// 掲げている火の玉の中心：見えている左手の骨の上 fireOrbHandLift m に、育った半径の分を足した所（手に埋まらない）。
// 左手を読めない時は、ボスの頭の上。
Vec3 HeldPoint(const Boss& boss, float radius) {
    Vec3 hand{};
    if (!BossAnimBody::LeftHandPoint(boss, hand))
        hand = {boss.ground.x, boss.ground.y + boss.bodyHalfHeight * 2.0f, boss.ground.z};
    return {hand.x, hand.y + boss.fireOrbHandLift + radius, hand.z};
}

// 着弾する所（床の高さ）：ボスの向きの前、止めた所（プレイヤーの足元）までの距離を fireOrbMinDistance〜MaxDistance に
// 収めた所。闘技場の外へは出さない。
Vec3 LandingPoint(const Boss& boss) {
    const Vec3 aim{boss.aimPoint.x, boss.ground.y, boss.aimPoint.z};
    const float nearest = std::max(0.0f, boss.fireOrbMinDistance);
    const float farthest = std::max(nearest, boss.fireOrbMaxDistance);
    const float distance = std::clamp(FlatLength(Sub(aim, boss.ground)), nearest, farthest);
    Vec3 to = Add(boss.ground, Mul(Forward(boss.yaw), distance));
    BossMoveExecutor::ClampToArena(boss, to);
    return to;
}

// 向きと着弾する所を止める（ここから投げるまで向き直らない。転がる時機で着弾の所から外れられる）。
void Lock(BossFrame& frame) {
    Boss& boss = frame.boss;
    boss.fireOrb.locked = true;
    boss.aimFrozen = true;
    boss.aimPoint = frame.player != nullptr ? frame.playerCenter : Add(boss.ground, Forward(boss.yaw));
    LogExtra<192>(boss, "FireOrbLock", "toThrow=%d aim=(%.3f,%.3f) distance=%.2f",
                  boss.fireOrb.throwFrame - BossPose::MoveFrame(boss, CurrentMove(boss)),
                  static_cast<double>(boss.aimPoint.x), static_cast<double>(boss.aimPoint.z),
                  static_cast<double>(FlatLength(Sub(PlayerGround(frame), boss.ground))));
}

void Throw(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    state.stage = BossFireOrbStage::Flying;
    state.grow = 1.0f;
    state.radius = boss.fireOrbFullRadius;
    state.from = state.position;
    state.to = LandingPoint(boss);
    state.throwTick = boss.tick;
    state.flightFrames = std::max(1, boss.fireOrbFlightFrames);
    state.move = boss.move;
    state.strike = std::max(0, HitWindows(move) - 1);
    state.burningBefore = BurnFieldAccess::GetBurningArea(frame.world);
    LogExtra<256>(
        boss, "FireOrbThrow", "from=(%.2f,%.2f,%.2f) to=(%.2f,%.2f) reach=%.2f flight=%d playerToLanding=%.2f",
        static_cast<double>(state.from.x), static_cast<double>(state.from.y), static_cast<double>(state.from.z),
        static_cast<double>(state.to.x), static_cast<double>(state.to.z),
        static_cast<double>(FlatLength(Sub(state.to, boss.ground))), state.flightFrames,
        static_cast<double>(frame.player != nullptr ? FlatLength(Sub(PlayerGround(frame), state.to)) : -1.0f));
}

// 着弾：爆ぜてプレイヤーへ当て（吹っ飛び・燃え移り。無敵なら抜ける）、見た目の爆発・揺れを頼み、そこから輪を広げ、
// 池の火を塗る。放射の火は、輪と一緒に Spread が外へ伸ばす。
void Land(BossFrame& frame) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    state.stage = BossFireOrbStage::None;
    state.position = state.to;
    state.landPoint = state.to;
    state.landTick = boss.tick;
    ++state.landCount;
    const BossMove* move = BossRules::GetMove(boss, state.move);
    float playerDistance = -1.0f;
    bool reached = false, hit = false, dodged = false;
    const float radius = std::max(0.0f, boss.fireOrbBlastRadius);
    if (frame.player != nullptr && move != nullptr) {
        const Vec3 offset = Sub(frame.playerCenter, state.to);
        playerDistance = FlatLength(offset);
        // 地面の爆発なので、体の中心が半径より高い所（跳んで越える・筋斗雲）には届かない。
        reached = playerDistance <= radius + boss.playerHitRadius && offset.y <= radius;
        const BossStrikeData& strike = BossMoveTable::Strike(*move, state.strike);
        if (reached && strike.damage > 0)
            hit = BossWaves::HitPlayer(frame, strike.damage, offset, strike.blow, state.move, state.strike, "fireOrb",
                                       true, &dodged);
    }
    // 見た目：叩きつけの爆発（エフェクトがあるシーン）と場の火の域の火球、カメラの揺れ。
    const bool burst =
        !!boss.fireOrbBurstEffect.IsSet() || !!boss.burstEffect.IsSet() || !!boss.burstMistEffect.IsSet();
    boss.feedback.burstPending = burst;
    boss.feedback.burstScale = 1.0f;
    const float lift = boss.hitBlastRadius * boss.fireOrbBlastScale * 0.5f;
    BossWaves::AddBlast(boss, {.pushPending = true,
                               .effectPending = true,
                               .fire = true,
                               .burst = burst,
                               .orb = true,
                               .burstScale = boss.burstScale * boss.fireOrbBurstScale,
                               .scale = boss.fireOrbBlastScale,
                               .position = {state.to.x, state.to.y + lift, state.to.z}});
    state.ringId = 0;
    state.spreading = false;
    if (move != nullptr) {
        state.ringId = BossWaves::SpawnRing(frame, state.move, state.strike, state.to);
        BossBurnMarks::OrbLanded(frame, *move, state.strike, state.to);
        state.spreading =
            BossBurnMarks::Find(*move, BossBurnShape::Radial, state.strike, boss.lastPhaseNumber) != nullptr;
        state.spreadRadius = 0.0f;
        state.spreadMax = std::max(BossMoveTable::Strike(*move, state.strike).size, boss.kickRingStartRadius);
        state.spreadYaw = YawOf(FlatNormalize(Sub(state.to, boss.ground), Forward(boss.yaw)));
    }
    GameLog::InfoBounded<320>(
        "Boss",
        "FireOrbLand tick=%llu at=(%.2f,%.2f) radius=%.2f playerDistance=%.2f reached=%d hit=%d dodged=%d ring=%llu",
        static_cast<unsigned long long>(boss.tick), static_cast<double>(state.to.x), static_cast<double>(state.to.z),
        static_cast<double>(radius), static_cast<double>(playerDistance), static_cast<int>(reached),
        static_cast<int>(hit), static_cast<int>(dodged), static_cast<unsigned long long>(state.ringId));
}

// 放射の火：着弾の輪がいま広がった半径まで、線を外へ伸ばして塗る。輪が消えたら（当たった・広がりきった）最大の半径まで
// 塗って終える。
void Spread(BossFrame& frame) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    const BossMove* move = BossRules::GetMove(boss, state.move);
    if (move == nullptr) {
        state.spreading = false;
        return;
    }
    float reach = state.spreadMax;
    for (const BossWave& wave : boss.waves) {
        if (wave.active && wave.ring && wave.id == state.ringId)
            reach = std::min(wave.radius, state.spreadMax);
    }
    if (reach > state.spreadRadius) {
        BossBurnMarks::OrbSpread(frame, *move, state.strike, state.to, state.spreadRadius, reach, state.spreadYaw);
        state.spreadRadius = reach;
    }
    if (state.spreadRadius < state.spreadMax)
        return;
    state.spreading = false;
    const float after = BurnFieldAccess::GetBurningArea(frame.world);
    GameLog::InfoBounded<224>(
        "Boss", "FireOrbSpreadDone tick=%llu reach=%.2f burningBefore=%.2f burningAfter=%.2f fraction=%.3f",
        static_cast<unsigned long long>(boss.tick), static_cast<double>(state.spreadMax),
        static_cast<double>(state.burningBefore), static_cast<double>(after),
        static_cast<double>(BurnFieldAccess::GetBurningFraction(frame.world)));
}

} // namespace

void BossFireOrb::Begin(Boss& boss, const BossMove& move) {
    BossFireOrbState& state = boss.fireOrb;
    // 掲げていた火の玉は、次の技へ移ったら消える（落ちている火の玉はそのまま）。
    Stop(boss);
    if (move.type != BossMoveType::FireOrb)
        return;
    // 前の火の玉がまだ落ちている（投げた直後に打ち切られて、すぐまた炎爆）：新しい火の玉は作らない。
    if (state.stage == BossFireOrbStage::Flying) {
        Log(boss, "FireOrbBusy");
        return;
    }
    int bornStart = 0, bornLength = 0, throwStart = 0, throwLength = 0;
    if (!Window(move, 0, bornStart, bornLength) ||
        !Window(move, std::max(0, HitWindows(move) - 1), throwStart, throwLength))
        return;
    state.stage = BossFireOrbStage::Gather;
    state.locked = false;
    state.grow = 0.0f;
    state.radius = 0.0f;
    state.bornFrame = bornStart;
    state.throwFrame =
        throwStart + std::clamp(static_cast<int>(std::lround(static_cast<float>(throwLength) * boss.fireOrbThrowShare)),
                                0, std::max(0, throwLength - 1));
}

void BossFireOrb::Step(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    if (move.type != BossMoveType::FireOrb ||
        (state.stage != BossFireOrbStage::Gather && state.stage != BossFireOrbStage::Held))
        return;
    const int now = BossPose::MoveFrame(boss, move);
    if (state.stage == BossFireOrbStage::Gather) {
        if (boss.phase == BossActPhase::Pre || now < state.bornFrame)
            return;
        state.stage = BossFireOrbStage::Held;
        state.radius = boss.fireOrbStartRadius;
        state.position = HeldPoint(boss, state.radius);
        LogExtra<160>(boss, "FireOrbBorn", "at=(%.2f,%.2f,%.2f) throwIn=%d", static_cast<double>(state.position.x),
                      static_cast<double>(state.position.y), static_cast<double>(state.position.z),
                      state.throwFrame - now);
    }
    const int toThrow = state.throwFrame - now;
    state.grow = Share(now - state.bornFrame, std::max(1, state.throwFrame - state.bornFrame));
    state.radius = boss.fireOrbStartRadius + (boss.fireOrbFullRadius - boss.fireOrbStartRadius) * EaseOut(state.grow);
    state.position = HeldPoint(boss, state.radius);
    // 掲げている間はプレイヤーへ向き直り、投げる「追尾を止める F」前に止める。
    if (!state.locked && toThrow <= std::max(0, move.trackStopFrames))
        Lock(frame);
    if (!state.locked)
        BossMoveExecutor::FaceRate(frame, boss.fireOrbTurnRate);
    boss.aimFrozen = state.locked;
    if (toThrow <= 0)
        Throw(frame, move);
}

void BossFireOrb::Stop(Boss& boss) {
    BossFireOrbState& state = boss.fireOrb;
    if (state.stage != BossFireOrbStage::Gather && state.stage != BossFireOrbStage::Held)
        return;
    const bool held = state.stage == BossFireOrbStage::Held;
    state.stage = BossFireOrbStage::None;
    state.locked = false;
    GameLog::InfoBounded<160>("Boss", "FireOrbFizzle tick=%llu held=%d grow=%.2f",
                              static_cast<unsigned long long>(boss.tick), static_cast<int>(held),
                              static_cast<double>(state.grow));
}

void BossFireOrb::Fly(BossFrame& frame) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    if (state.stage == BossFireOrbStage::Flying) {
        if (boss.state == BossState::Dead) {
            state.stage = BossFireOrbStage::None;
            state.spreading = false;
            GameLog::InfoBounded<96>("Boss", "FireOrbDropped tick=%llu", static_cast<unsigned long long>(boss.tick));
            return;
        }
        const float u = Share(static_cast<int>(boss.tick - state.throwTick), state.flightFrames);
        // まっすぐの線に、真ん中で fireOrbArcHeight m 持ち上がる弧を足す。
        Vec3 at = Lerp(state.from, state.to, u);
        at.y += boss.fireOrbArcHeight * 4.0f * u * (1.0f - u);
        state.position = at;
        if (u >= 1.0f)
            Land(frame);
    }
    if (state.spreading)
        Spread(frame);
}

void BossFireOrb::Clear(Boss& boss) {
    // 着弾の回数・所は、エフェクトが増えたのを見るので残す。
    const BossFireOrbState previous = boss.fireOrb;
    boss.fireOrb = {};
    boss.fireOrb.landPoint = previous.landPoint;
    boss.fireOrb.landTick = previous.landTick;
    boss.fireOrb.landCount = previous.landCount;
}

} // namespace Project_TD2_2
