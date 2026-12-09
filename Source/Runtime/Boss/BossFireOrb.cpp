#include "BossFireOrb.h"
#include "../Common/GameSound.h"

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

// プレイヤーの足元（床の高さ）。いなければ、ボスの前 fireOrbMinDistance m。
Vec3 AimFloor(const BossFrame& frame) {
    const Boss& boss = frame.boss;
    if (frame.player == nullptr)
        return Add(boss.ground, Mul(Forward(boss.yaw), std::max(0.0f, boss.fireOrbMinDistance)));
    return {frame.playerCenter.x, boss.ground.y, frame.playerCenter.z};
}

// 空から落ちて来る火球の始めの所：着弾する所 to の上 fireRainHeight m を、ボスの側へ fireRainSlant 度だけ傾けた所
// （ボスの方から斜めに落ちて来るので、ボスを見ているカメラに長く映る）。着弾する所がボスの足元なら、ボスの後ろへ傾ける。
Vec3 SkyPoint(const Boss& boss, Vec3 to) {
    const float height = std::max(1.0f, boss.fireRainHeight);
    const float lean = std::tan(std::clamp(boss.fireRainSlant, 0.0f, 80.0f) * kTau / 360.0f) * height;
    const Vec3 back = FlatNormalize(Sub(boss.ground, to), Mul(Forward(boss.yaw), -1.0f));
    return {to.x + back.x * lean, to.y + height, to.z + back.z * lean};
}

// 落ちる線の上の進み（0〜1）：ゆっくり動き出して、終わりほど速い。
float FallShare(float frames, int total) {
    const float u = std::clamp(frames / static_cast<float>(std::max(1, total)), 0.0f, 1.0f);
    return u * (0.6f + 0.4f * u);
}

// 火の玉そのものが着弾する所（床の高さ）：ボスから狙い（止めた所。止める前に打ち切られていれば、いまのプレイヤーの
// 足元）への向きに、距離を fireOrbMinDistance〜MaxDistance に収めた所。闘技場の外へは出さない。
Vec3 LandingPoint(const BossFrame& frame) {
    const Boss& boss = frame.boss;
    const Vec3 aim = boss.fireOrb.locked ? Vec3{boss.aimPoint.x, boss.ground.y, boss.aimPoint.z} : AimFloor(frame);
    const float nearest = std::max(0.0f, boss.fireOrbMinDistance);
    const float farthest = std::max(nearest, boss.fireOrbMaxDistance);
    const Vec3 toward = FlatNormalize(Sub(aim, boss.ground), Forward(boss.yaw));
    Vec3 to = Add(boss.ground, Mul(toward, std::clamp(FlatLength(Sub(aim, boss.ground)), nearest, farthest)));
    BossMoveExecutor::ClampToArena(boss, to);
    return to;
}

// 向きと、火の玉そのものが着弾する所を止める（ここから叩き落とすまで向き直らない。転がる時機で着弾の所から外れられる）。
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

// 空へ放つ：火の玉は左手を離れて空へ上り、見えなくなる。ここから先は tick で進む（技が打ち切られても降りきる）。
void Launch(BossFrame& frame, const BossMove& move, int toThrow) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    state.stage = BossFireOrbStage::Rain;
    state.grow = 1.0f;
    state.radius = boss.fireOrbFullRadius;
    state.launchTick = boss.tick;
    state.launchFrom = state.position;
    state.anchor = {state.position.x, state.position.y + std::max(0.0f, boss.fireRainRise), state.position.z};
    state.riseFrames = std::max(1, boss.fireRainRiseFrames);
    ++state.launchCount;
    state.rainAim = AimFloor(frame);
    state.rainYaw = boss.yaw;
    state.rainCount = std::clamp(boss.fireRainCount, 0, static_cast<int>(kBossFireRainCapacity));
    state.rainSpawned = 0;
    state.rainHits = 0;
    state.nextBallTick = boss.tick + static_cast<uint64_t>(state.riseFrames + std::max(1, boss.fireRainIntervalFrames));
    for (BossFireRainBall& ball : state.balls)
        ball.active = false;
    state.plungeTick = boss.tick + static_cast<uint64_t>(std::max(1, toThrow));
    state.plunging = false;
    state.landed = false;
    state.move = boss.move;
    state.strike = std::max(0, HitWindows(move) - 1);
    state.burningBefore = BurnFieldAccess::GetBurningArea(frame.world);
    GameSound::PlayAt(Se::BossBombardmentShot, {state.launchFrom.x, state.launchFrom.y, state.launchFrom.z});
    LogExtra<224>(boss, "FireOrbLaunch", "from=(%.2f,%.2f,%.2f) anchorY=%.2f balls=%d plungeIn=%d",
                  static_cast<double>(state.launchFrom.x), static_cast<double>(state.launchFrom.y),
                  static_cast<double>(state.launchFrom.z), static_cast<double>(state.anchor.y), state.rainCount,
                  toThrow);
}

// 小さい火球を 1 つ、空に現す。狙いは、放った時とこの時のプレイヤーの足元の間（fireRainFollow）に、進む先の分
// （fireRainLead）を足した所。そこから、1 つ目は真ん中、後ほど外へ、向きを黄金角ずつ回しながら散らす。現れた後は
// 追わない。
void SpawnBall(BossFrame& frame) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    const int index = state.rainSpawned++;
    state.nextBallTick = boss.tick + static_cast<uint64_t>(std::max(1, boss.fireRainIntervalFrames));
    BossFireRainBall* slot = nullptr;
    for (BossFireRainBall& ball : state.balls) {
        if (!ball.active) {
            slot = &ball;
            break;
        }
    }
    if (slot == nullptr)
        return;
    const int fall = std::max(1, boss.fireRainFallFrames);
    Vec3 base = Lerp(state.rainAim, AimFloor(frame), std::clamp(boss.fireRainFollow, 0.0f, 1.0f));
    if (frame.player != nullptr) {
        const Vec3 velocity = frame.player->moveVelocity;
        const float ahead = static_cast<float>(fall) / kFramesPerSecond * std::max(0.0f, boss.fireRainLead);
        base = Add(base, Mul(Vec3{velocity.x, 0.0f, velocity.z}, ahead));
    }
    constexpr float kGoldenAngle = 2.39996323f;
    const float share =
        state.rainCount > 1 ? static_cast<float>(index) / static_cast<float>(state.rainCount - 1) : 0.0f;
    const float reach = std::max(0.0f, boss.fireRainScatter) * std::sqrt(share);
    Vec3 to = Add(base, Mul(Forward(state.rainYaw + kGoldenAngle * static_cast<float>(index)), reach));
    to.y = boss.ground.y;
    BossMoveExecutor::ClampToArena(boss, to);
    *slot = {};
    slot->active = true;
    slot->serial = ++state.ballSerial;
    slot->bornTick = boss.tick;
    slot->fallFrames = fall;
    slot->from = SkyPoint(boss, to);
    slot->to = to;
    GameLog::InfoBounded<256>(
        "Boss", "FireRainBall tick=%llu n=%d/%d from=(%.2f,%.2f,%.2f) to=(%.2f,%.2f) playerToLanding=%.2f fall=%d",
        static_cast<unsigned long long>(boss.tick), index + 1, state.rainCount, static_cast<double>(slot->from.x),
        static_cast<double>(slot->from.y), static_cast<double>(slot->from.z), static_cast<double>(to.x),
        static_cast<double>(to.z),
        static_cast<double>(frame.player != nullptr ? FlatLength(Sub(PlayerGround(frame), to)) : -1.0f), fall);
}

// 着弾の当たり：center（床の高さ）から半径 radius の爆発がプレイヤーへ届けば当てる（吹っ飛び・燃え移り。無敵なら
// 抜ける）。地面の爆発なので、体の中心が半径より高い所（跳んで越える・筋斗雲）には届かない。knock が偽なら、
// 技の表が吹っ飛びでも、のけぞりだけにする。
struct BlastHit {
    float playerDistance = -1.0f;
    bool reached = false;
    bool hit = false;
    bool dodged = false;
};
BlastHit HitAround(BossFrame& frame, const BossFireOrbState& state, const BossMove* move, Vec3 center, float radius,
                   float damageShare, bool knock, const char* source) {
    const Boss& boss = frame.boss;
    BlastHit result;
    if (frame.player == nullptr || move == nullptr)
        return result;
    const Vec3 offset = Sub(frame.playerCenter, center);
    result.playerDistance = FlatLength(offset);
    result.reached = result.playerDistance <= radius + boss.playerHitRadius && offset.y <= std::max(radius, 1.5f);
    const BossStrikeData& strike = BossMoveTable::Strike(*move, state.strike);
    const int damage = static_cast<int>(std::lround(static_cast<float>(strike.damage) * damageShare));
    if (result.reached && damage > 0)
        result.hit = BossWaves::HitPlayer(frame, damage, FlatNormalize(offset, Forward(boss.yaw)), strike.blow && knock,
                                          state.move, state.strike, source, true, &result.dodged);
    return result;
}

// 着弾の見た目を頼む：場の火の域の芯の火球（coreScale。当たった所の爆発に対する倍）と、着弾の爆発のエフェクト
// （当たる半径に合わせた大きさ）、カメラの揺れ（shake。叩きつけの揺れに掛ける倍）。
void RequestImpact(Boss& boss, Vec3 center, float radius, float coreScale, float shake) {
    if (shake > 0.0f) {
        boss.feedback.burstPending = true;
        boss.feedback.burstScale = shake;
    }
    const float lift = boss.hitBlastRadius * coreScale * 0.5f;
    BossWaves::AddBlast(boss, {.pushPending = true,
                               .effectPending = true,
                               .fire = true,
                               .rain = true,
                               .effectScale = radius * 0.5f * boss.fireRainImpactScale,
                               .scale = coreScale,
                               .position = {center.x, center.y + lift, center.z}});
}

// 小さい火球の着弾の輪（fireRainSpread）：火の玉そのものの着弾と同じ輪（表の判定サイズ × fireRainRingScale まで、
// 斬撃速度で広がる。広がりきった所に表の「輪」の火）を出し、表に「放射」があれば、輪と一緒に放射の火を伸ばす
// （SpreadRain）。輪の当たりは、小さい火球の威力の倍（fireRainDamageShare）と吹っ飛び（fireRainKnockback）に従う。
void RainRing(BossFrame& frame, const BossMove& move, Vec3 at) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    const uint64_t id = BossWaves::SpawnRing(frame, state.move, state.strike, at);
    float max = 0.0f;
    for (BossWave& wave : boss.waves) {
        if (!wave.active || wave.id != id)
            continue;
        wave.lite = true;
        wave.maxRadius = std::max(wave.radius, wave.maxRadius * std::max(0.0f, boss.fireRainRingScale));
        wave.width = wave.fullWidth = wave.maxRadius;
        wave.damage =
            static_cast<int>(std::lround(static_cast<float>(wave.damage) * std::max(0.0f, boss.fireRainDamageShare)));
        wave.blow = wave.blow && boss.fireRainKnockback;
        max = wave.maxRadius;
    }
    if (id == 0 || max <= 0.0f ||
        BossBurnMarks::Find(move, BossBurnShape::Radial, state.strike, boss.lastPhaseNumber) == nullptr)
        return;
    for (BossFireSpread& spread : state.rainSpreads) {
        if (spread.active)
            continue;
        spread = {.active = true,
                  .ringId = id,
                  .center = at,
                  .radius = 0.0f,
                  .max = max,
                  .yaw = YawOf(FlatNormalize(Sub(at, boss.ground), Forward(boss.yaw)))};
        return;
    }
}

// 小さい火球の着弾：小さく爆ぜて当て（既定ではのけぞりだけ）、表の残す火に池があれば、小さい火を残す。1 回の炎爆で
// 当たるのは fireRainMaxHits 回まで（のけぞっている間に続けて当たらない）。fireRainSpread なら輪も広げる。
void LandBall(BossFrame& frame, BossFireRainBall& ball) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    ball.active = false;
    const BossMove* move = BossRules::GetMove(boss, state.move);
    const float radius = std::max(0.0f, boss.fireRainBlastRadius);
    const bool spent = boss.fireRainMaxHits > 0 && state.rainHits >= boss.fireRainMaxHits;
    const BlastHit result =
        HitAround(frame, state, move, ball.to, radius, spent ? 0.0f : std::max(0.0f, boss.fireRainDamageShare),
                  boss.fireRainKnockback, "fireRain");
    state.rainHits += result.hit ? 1 : 0;
    RequestImpact(boss, ball.to, radius, boss.fireRainBlastScale, boss.fireRainShake);
    GameSound::PlayAt(Se::BossBombardmentImpact, {ball.to.x, ball.to.y, ball.to.z});
    const BossBurnMark* pool =
        move != nullptr ? BossBurnMarks::Find(*move, BossBurnShape::Pool, state.strike, boss.lastPhaseNumber) : nullptr;
    if (pool != nullptr && boss.fireRainPoolRadius > 0.0f)
        BurnFieldAccess::PaintDisc(frame.world, ball.to, boss.fireRainPoolRadius, pool->seconds);
    if (move != nullptr && boss.fireRainSpread)
        RainRing(frame, *move, ball.to);
    GameLog::InfoBounded<288>(
        "Boss",
        "FireRainLand tick=%llu n=%u at=(%.2f,%.2f) radius=%.2f playerDistance=%.2f reached=%d hit=%d dodged=%d "
        "spent=%d",
        static_cast<unsigned long long>(boss.tick), ball.serial, static_cast<double>(ball.to.x),
        static_cast<double>(ball.to.z), static_cast<double>(radius), static_cast<double>(result.playerDistance),
        static_cast<int>(result.reached), static_cast<int>(result.hit), static_cast<int>(result.dodged),
        static_cast<int>(spent));
}

// 叩き落とす：空へ上った火の玉そのものが、着弾する所へ落ちて来る。まだ出していない小さい火球は出さない。
void Plunge(BossFrame& frame) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    state.plunging = true;
    state.to = LandingPoint(frame);
    state.from = SkyPoint(boss, state.to);
    state.position = state.from;
    state.throwTick = boss.tick;
    state.flightFrames = std::max(1, boss.fireOrbFlightFrames);
    GameSound::PlayAt(Se::BossFireballLargeFall, {state.from.x, state.from.y, state.from.z});
    GameLog::InfoBounded<288>(
        "Boss",
        "FireOrbPlunge tick=%llu from=(%.2f,%.2f,%.2f) to=(%.2f,%.2f) reach=%.2f flight=%d "
        "playerToLanding=%.2f skipped=%d",
        static_cast<unsigned long long>(boss.tick), static_cast<double>(state.from.x),
        static_cast<double>(state.from.y), static_cast<double>(state.from.z), static_cast<double>(state.to.x),
        static_cast<double>(state.to.z), static_cast<double>(FlatLength(Sub(state.to, boss.ground))),
        state.flightFrames,
        static_cast<double>(frame.player != nullptr ? FlatLength(Sub(PlayerGround(frame), state.to)) : -1.0f),
        state.rainCount - state.rainSpawned);
    state.rainSpawned = state.rainCount;
}

// 火の玉そのものの着弾：爆ぜてプレイヤーへ当て（吹っ飛び・燃え移り。無敵なら抜ける）、見た目の爆発・揺れを頼み、
// そこから輪を広げ、池の火を塗る。放射の火は、輪と一緒に Spread が外へ伸ばす。
void Land(BossFrame& frame) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    state.landed = true;
    state.position = state.to;
    state.landPoint = state.to;
    state.landTick = boss.tick;
    ++state.landCount;
    const BossMove* move = BossRules::GetMove(boss, state.move);
    const float radius = std::max(0.0f, boss.fireOrbBlastRadius);
    const BlastHit result = HitAround(frame, state, move, state.to, radius, 1.0f, true, "fireOrb");
    RequestImpact(boss, state.to, radius, boss.fireOrbBlastScale, 1.0f);
    GameSound::PlayAt(Se::BossFireballLargeImpact, {state.to.x, state.to.y, state.to.z});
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
        static_cast<double>(radius), static_cast<double>(result.playerDistance), static_cast<int>(result.reached),
        static_cast<int>(result.hit), static_cast<int>(result.dodged), static_cast<unsigned long long>(state.ringId));
}

// 放射の火を、輪 ringId がいま広がった半径まで外へ伸ばして塗る（radius は塗り終えた半径）。輪が消えたら（当たった・
// 広がりきった）最大の半径まで塗る。塗り終えたら真。
bool SpreadStep(BossFrame& frame, const BossMove& move, int strike, uint64_t ringId, Vec3 center, float& radius,
                float max, float yaw) {
    float reach = max;
    for (const BossWave& wave : frame.boss.waves) {
        if (wave.active && wave.ring && wave.id == ringId)
            reach = std::min(wave.radius, max);
    }
    if (reach > radius) {
        BossBurnMarks::OrbSpread(frame, move, strike, center, radius, reach, yaw);
        radius = reach;
    }
    return radius >= max;
}

// 小さい火球の着弾の放射の火（輪ごと）。
void SpreadRain(BossFrame& frame) {
    BossFireOrbState& state = frame.boss.fireOrb;
    const BossMove* move = BossRules::GetMove(frame.boss, state.move);
    for (BossFireSpread& spread : state.rainSpreads) {
        if (spread.active && (move == nullptr || SpreadStep(frame, *move, state.strike, spread.ringId, spread.center,
                                                            spread.radius, spread.max, spread.yaw)))
            spread.active = false;
    }
}

// 火の玉そのものの着弾の放射の火：着弾の輪と一緒に外へ伸ばし、塗り終えたら記録する。
void Spread(BossFrame& frame) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    const BossMove* move = BossRules::GetMove(boss, state.move);
    if (move == nullptr) {
        state.spreading = false;
        return;
    }
    if (!SpreadStep(frame, *move, state.strike, state.ringId, state.to, state.spreadRadius, state.spreadMax,
                    state.spreadYaw))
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
    // 掲げていた火の玉は、次の技へ移ったら消える（空へ放った後の火の玉と火球はそのまま降る）。
    Stop(boss);
    if (move.type != BossMoveType::FireOrb)
        return;
    // 前の火の玉がまだ降っている（放った直後に打ち切られて、すぐまた炎爆）：新しい火の玉は作らない。
    if (state.stage == BossFireOrbStage::Rain) {
        Log(boss, "FireOrbBusy");
        return;
    }
    int bornStart = 0, bornLength = 0, throwStart = 0, throwLength = 0;
    if (!Window(move, 0, bornStart, bornLength) ||
        !Window(move, std::max(0, HitWindows(move) - 1), throwStart, throwLength))
        return;
    state.stage = BossFireOrbStage::Gather;
    state.casting = true;
    state.locked = false;
    state.grow = 0.0f;
    state.radius = 0.0f;
    state.bornFrame = bornStart;
    state.throwFrame =
        throwStart + std::clamp(static_cast<int>(std::lround(static_cast<float>(throwLength) * boss.fireOrbThrowShare)),
                                0, std::max(0, throwLength - 1));
    // 放つのは、生まれた次の F より後、叩き落とす F より前。
    state.launchFrame = std::clamp(state.throwFrame - std::max(1, boss.fireRainLeadFrames), state.bornFrame + 1,
                                   std::max(state.bornFrame + 1, state.throwFrame - 1));
}

void BossFireOrb::Step(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    // 前の炎爆の火の玉がまだ降っている間に始めた炎爆（casting が偽）は、何もしない。
    if (move.type != BossMoveType::FireOrb || !state.casting || state.stage == BossFireOrbStage::None)
        return;
    const int now = BossPose::MoveFrame(boss, move);
    if (state.stage == BossFireOrbStage::Gather) {
        if (boss.phase == BossActPhase::Pre || now < state.bornFrame)
            return;
        state.stage = BossFireOrbStage::Held;
        state.radius = boss.fireOrbStartRadius;
        state.position = HeldPoint(boss, state.radius);
        LogExtra<160>(boss, "FireOrbBorn", "at=(%.2f,%.2f,%.2f) launchIn=%d throwIn=%d",
                      static_cast<double>(state.position.x), static_cast<double>(state.position.y),
                      static_cast<double>(state.position.z), state.launchFrame - now, state.throwFrame - now);
    }
    // 火の玉そのものが落ち始めるまで（叩き落とす所から fireOrbPlungeDelayFrames 遅らせる）。
    const int toThrow = state.throwFrame - now + std::max(0, boss.fireOrbPlungeDelayFrames);
    if (state.stage == BossFireOrbStage::Held) {
        state.grow = Share(now - state.bornFrame, std::max(1, state.launchFrame - state.bornFrame));
        state.radius =
            boss.fireOrbStartRadius + (boss.fireOrbFullRadius - boss.fireOrbStartRadius) * EaseOut(state.grow);
        state.position = HeldPoint(boss, state.radius);
        if (now >= state.launchFrame)
            Launch(frame, move, toThrow);
    }
    // 掲げている間・空に留めている間はプレイヤーへ向き直り、叩き落とす「追尾を止める F」前に止める。
    if (state.plunging || state.landed)
        return;
    if (!state.locked && toThrow <= std::max(0, move.trackStopFrames))
        Lock(frame);
    if (!state.locked)
        BossMoveExecutor::FaceRate(frame, boss.fireOrbTurnRate);
    boss.aimFrozen = state.locked;
    if (state.stage == BossFireOrbStage::Rain && toThrow <= 0)
        Plunge(frame);
}

void BossFireOrb::Stop(Boss& boss) {
    BossFireOrbState& state = boss.fireOrb;
    const bool casting = state.casting;
    state.casting = false;
    // 空へ放った後は、技と切り離して降りきる（火の玉そのものは、予定の tick に落ち始める）。
    if (state.stage != BossFireOrbStage::Gather && state.stage != BossFireOrbStage::Held) {
        if (casting && !state.plunging)
            state.locked = false;
        return;
    }
    const bool held = state.stage == BossFireOrbStage::Held;
    state.stage = BossFireOrbStage::None;
    state.locked = false;
    GameLog::InfoBounded<160>("Boss", "FireOrbFizzle tick=%llu held=%d grow=%.2f",
                              static_cast<unsigned long long>(boss.tick), static_cast<int>(held),
                              static_cast<double>(state.grow));
}

Vec3 BossFireOrb::RisePoint(const BossFireOrbState& state, float frames) {
    // ゆっくり手を離れて、速くなりながら空へ抜ける。
    const float u = std::clamp(frames / static_cast<float>(std::max(1, state.riseFrames)), 0.0f, 1.0f);
    return Lerp(state.launchFrom, state.anchor, u * (0.25f + 0.75f * u));
}

Vec3 BossFireOrb::PlungePoint(const BossFireOrbState& state, float frames) {
    return Lerp(state.from, state.to, FallShare(frames, state.flightFrames));
}

Vec3 BossFireOrb::BallPoint(const BossFireRainBall& ball, float frames) {
    return Lerp(ball.from, ball.to, FallShare(frames, ball.fallFrames));
}

void BossFireOrb::Fly(BossFrame& frame) {
    Boss& boss = frame.boss;
    BossFireOrbState& state = boss.fireOrb;
    if (state.stage == BossFireOrbStage::Rain) {
        if (boss.state == BossState::Dead) {
            state.stage = BossFireOrbStage::None;
            state.spreading = false;
            for (BossFireRainBall& ball : state.balls)
                ball.active = false;
            GameLog::InfoBounded<96>("Boss", "FireOrbDropped tick=%llu", static_cast<unsigned long long>(boss.tick));
            return;
        }
        const int sinceLaunch = static_cast<int>(boss.tick - state.launchTick);
        if (!state.landed) {
            // 技が打ち切られていても、予定の tick に落ち始める。
            if (!state.plunging && boss.tick >= state.plungeTick)
                Plunge(frame);
            if (state.plunging) {
                const int falling = static_cast<int>(boss.tick - state.throwTick);
                state.position = PlungePoint(state, static_cast<float>(falling));
                if (falling >= state.flightFrames)
                    Land(frame);
            } else {
                state.position = RisePoint(state, static_cast<float>(sinceLaunch));
            }
        }
        if (!state.plunging && state.rainSpawned < state.rainCount && sinceLaunch >= state.riseFrames &&
            boss.tick >= state.nextBallTick)
            SpawnBall(frame);
        bool falling = false;
        for (BossFireRainBall& ball : state.balls) {
            if (!ball.active)
                continue;
            if (static_cast<int>(boss.tick - ball.bornTick) >= ball.fallFrames)
                LandBall(frame, ball);
            else
                falling = true;
        }
        if (state.landed && !falling) {
            state.stage = BossFireOrbStage::None;
            state.locked = false;
        }
    }
    if (state.spreading)
        Spread(frame);
    SpreadRain(frame);
}

void BossFireOrb::Clear(Boss& boss) {
    // 着弾の回数・所、放った回数、火球の通し番号は、エフェクトが増えたのを見るので残す。
    const BossFireOrbState previous = boss.fireOrb;
    boss.fireOrb = {};
    boss.fireOrb.landPoint = previous.landPoint;
    boss.fireOrb.landTick = previous.landTick;
    boss.fireOrb.landCount = previous.landCount;
    boss.fireOrb.launchCount = previous.launchCount;
    boss.fireOrb.ballSerial = previous.ballSerial;
}

} // namespace Project_TD2_2
