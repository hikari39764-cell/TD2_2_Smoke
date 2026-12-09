#include "SerpentAttacks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Common/GameSound.h"
#include "../Gourd/GourdRules.h"
#include "../Player/PlayerRules.h"
#include "SerpentChaseRules.h"
#include "SerpentMotion.h"
#include "SerpentRail.h"

namespace Project_TD2_2::SerpentAttacks {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Add;
using VectorMath::Difference;
using VectorMath::Dot;
using VectorMath::Length;
using VectorMath::Scale;

// 攻撃の種類（SerpentAttackRuntime::lastPattern に番号で覚える）。
enum class Pattern {
    Curtain, // 幕：縦の雷で何列かを同時に塞ぐ（空いた列へ移る）
    Bars,    // 横の雷：何段かを同時に通す（空いた段へ移る）
    Sweep,   // 続けて来る幕：空いた列が 1 つずつずれていく
    Cross,   // 幕と横の雷が同時
    Aimed,   // プレイヤーの所へ縦の雷が続けて落ちる（止まらずに動く）
    Mist,    // 黒い霧の塊を吐く
};
// 追い上げの段：序盤・中盤・終盤。
enum class Tier { Far, Mid, Near };

// 同じ幕の雷が 2 本当たらないように、当たった後この秒は次の雷を当てない。
constexpr float kHitGuardSeconds = 0.3f;
// 雷・霧で倒れない設定の間、雲の上のプレイヤーに残す HP。
constexpr float kRideSpareHealth = 1.0f;
// 枠の前の向きを、プレイヤーの飛ぶ向きから取る速さの下限 (m/秒。これより遅ければ、大蛇の道筋の向き)。
constexpr float kHeadingSpeed = 4.0f;
// 落ちた tick に、雷の断面から前後へこれより離れていれば当たらない (m。予兆の間に断面が追い切れなかった時)。
constexpr float kStrikeDepth = 8.0f;
// 霧の塊を吐く所の、プレイヤーの前への長さの下限 (m。大蛇がこれより近い・横や後ろにいる時は、前のこの所から来る)。
constexpr float kMistMinAhead = 40.0f;
// 霧の塊を吐いた後、中盤からはこの割合で、この秒の後に横の雷を足す（吸いながらよける）。
constexpr float kMistBarsChance = 0.5f;
constexpr float kMistBarsDelay = 1.0f;
// 続けて来る幕・追う雷の数（中盤・終盤）。
constexpr int kRepeatMid = 3;
constexpr int kRepeatNear = 4;
// 追い付いた時に頭へ落ちる雷（見た目だけ）：数、最初の雷までの秒、続く雷の間の秒、空の出る所の高さと左右の間 (m)、
// 落ちた所で弾ける放電の大きさ（体の太さに対する倍率）。
constexpr int kCaughtBolts = 3;
constexpr float kCaughtFirstSeconds = 0.12f;
constexpr float kCaughtGapSeconds = 0.22f;
constexpr float kCaughtHeight = 85.0f;
constexpr float kCaughtSpread = 26.0f;
constexpr float kCaughtBurstScale = 2.5f;
constexpr float kTiny = 1e-4f;
const Vec3 kUp{0.0f, 1.0f, 0.0f};

float Random01(SerpentAttackRuntime& attack) {
    uint32_t& s = attack.random;
    if (s == 0u)
        s = 1u;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s >> 8) * (1.0f / 16777216.0f);
}

// 0 以上 count 未満の整数。
int RandomInt(SerpentAttackRuntime& attack, int count) {
    const int limit = std::max(count, 1);
    return std::min(limit - 1, static_cast<int>(Random01(attack) * static_cast<float>(limit)));
}

void Log(const char* what, uint64_t tick, uint32_t serial, Vec3 at, const char* extra) {
    GameLog::InfoBounded<320>("Serpent", "%s tick=%llu serial=%u at=(%.2f,%.2f,%.2f) %s", what,
                              static_cast<unsigned long long>(tick), serial, static_cast<double>(at.x),
                              static_cast<double>(at.y), static_cast<double>(at.z), extra);
}

const char* AxisName(SerpentBoltAxis axis) { return axis == SerpentBoltAxis::Vertical ? "V" : "H"; }

// 当たった：乗っていれば雲の上のまま HP を減らし、乗っていなければのけぞる。雲を少し遅くする。当たりが通ったか。
// 追跡戦は仕上げの見せ場なので、chaseHitsCanKill を入れない限り、雲の上では HP を kRideSpareHealth 残す（残りが
// それ以下なら、当たりは通らない）。
bool HitPlayer(Serpent& serpent, SerpentPlayerView& view, float damage, Vec3 from, float slowSeconds, float slowScale) {
    if (view.player == nullptr)
        return false;
    const float rideDamage =
        serpent.chaseHitsCanKill ? damage : std::min(damage, PlayerRules::GetHealth(*view.player) - kRideSpareHealth);
    const bool applied = view.riding ? PlayerRules::ApplyRideDamage(*view.player, rideDamage)
                                     : PlayerRules::ApplyDamage(*view.player, damage, Difference(view.center, from),
                                                                PlayerDamageKind::Stagger);
    if (!applied)
        return false;
    SerpentAttackRuntime& attack = serpent.attack;
    attack.slowScale = attack.slowLeft > 0.0f ? std::min(attack.slowScale, slowScale) : slowScale;
    attack.slowLeft = std::max(attack.slowLeft, slowSeconds);
    return true;
}

Tier TierOf(const Serpent& serpent) {
    const float progress = SerpentChaseRules::Progress(serpent);
    if (progress >= serpent.attackNearProgress)
        return Tier::Near;
    return progress >= serpent.attackMidProgress ? Tier::Mid : Tier::Far;
}

// ---- 枠と、列・段

// 今のプレイヤーの所と飛んでいる水平の向きで、攻撃を置く枠を取る。ほとんど止まっている時は、大蛇の道筋の向き。
SerpentStrikeFrame FrameNow(const Serpent& serpent) {
    const SerpentChaseRuntime& chase = serpent.chase;
    SerpentStrikeFrame frame;
    frame.origin = chase.lastPlayer;
    const Vec3 flat{chase.playerVelocity.x, 0.0f, chase.playerVelocity.z};
    const Vec3 along = SerpentRail::At(serpent, chase.playerArc).forward;
    frame.forward = Length(flat) >= kHeadingSpeed ? VectorMath::Normalize(flat, {0.0f, 0.0f, 1.0f})
                                                  : VectorMath::Normalize({along.x, 0.0f, along.z}, {0.0f, 0.0f, 1.0f});
    // 右＝前 × 上（カメラの画面の右と同じ取り方）。
    frame.right = VectorMath::Normalize(VectorMath::Cross(frame.forward, kUp), {-1.0f, 0.0f, 0.0f});
    return frame;
}

// 枠の中のプレイヤーの位置：前（origin から前へ m）・右・上。
Vec3 InFrame(const SerpentStrikeFrame& frame, Vec3 world) {
    const Vec3 offset = Difference(world, frame.origin);
    return {Dot(offset, frame.right), offset.y, Dot(offset, frame.forward)};
}

int Lanes(const Serpent& serpent) { return std::max(3, serpent.boltLanes | 1); }
int Levels(const Serpent& serpent) { return std::max(3, serpent.boltLevels | 1); }
// 列 lane・段 level の、枠の真ん中（プレイヤーの所）からの位置 (m)。
float LaneX(const Serpent& serpent, int lane) {
    return static_cast<float>(lane - Lanes(serpent) / 2) * serpent.boltLaneSpacing;
}
float LevelY(const Serpent& serpent, int level) {
    return static_cast<float>(level - Levels(serpent) / 2) * serpent.boltLevelSpacing;
}

// ---- 雷

// 予兆の雷を、落ちる時刻にプレイヤーがいる断面へ置く（落ちる boltLockSeconds 前からは動かさない）。左右・上下は
// 枠のまま動かさない。枠の無い雷（追い付いた時に頭へ落ちる雷）は、頭に合わせて動かす。
void PlaceBolt(Serpent& serpent, size_t slot) {
    SerpentBolt& bolt = serpent.state.bolts[slot];
    SerpentBoltPlan& plan = serpent.attack.boltPlan[slot];
    if (plan.axis == SerpentBoltAxis::None) {
        if (plan.pinned)
            return;
        const Vec3 moved = Difference(serpent.state.headPosition, bolt.target);
        bolt.target = serpent.state.headPosition;
        bolt.origin = Add(bolt.origin, moved);
        return;
    }
    const SerpentChaseRuntime& chase = serpent.chase;
    const SerpentStrikeFrame& frame = plan.frame;
    const float left = std::max(0.0f, bolt.phaseLength - bolt.phaseSeconds);
    if (chase.lastPlayerKnown && (left > serpent.boltLockSeconds || bolt.phaseSeconds <= 0.0f))
        plan.depth =
            InFrame(frame, chase.lastPlayer).z + std::max(Dot(chase.playerVelocity, frame.forward), 0.0f) * left;
    const Vec3 at = Add(frame.origin, Scale(frame.forward, plan.depth));
    if (plan.axis == SerpentBoltAxis::Vertical) {
        const Vec3 foot = Add(at, Scale(frame.right, plan.offset));
        bolt.origin = Add(foot, Scale(kUp, serpent.boltAboveMeters));
        bolt.target = Add(foot, Scale(kUp, -serpent.boltBelowMeters));
        bolt.mark = serpent.boltAboveMeters / std::max(serpent.boltAboveMeters + serpent.boltBelowMeters, 1.0f);
        return;
    }
    bolt.mark = 0.5f;
    const Vec3 middle = Add(at, Scale(kUp, plan.offset));
    // 出る側を雷ごとに替える（左から・右から）。
    const float side = (bolt.serial & 1u) != 0u ? 1.0f : -1.0f;
    bolt.origin = Add(middle, Scale(frame.right, -side * serpent.boltSideMeters));
    bolt.target = Add(middle, Scale(frame.right, side * serpent.boltSideMeters));
}

void StartBolt(Serpent& serpent, const SerpentStrikeFrame& frame, SerpentBoltAxis axis, float offset, float charge,
               uint64_t tick) {
    SerpentState& state = serpent.state;
    SerpentAttackRuntime& attack = serpent.attack;
    for (size_t slot = 0; slot < kSerpentBoltCapacity; ++slot) {
        SerpentBolt& bolt = state.bolts[slot];
        if (bolt.phase != SerpentBoltPhase::None)
            continue;
        bolt = {};
        bolt.phase = SerpentBoltPhase::Charge;
        bolt.phaseLength = std::max(charge, 0.05f);
        bolt.radius = axis == SerpentBoltAxis::Vertical ? serpent.boltHalfWidth : serpent.boltHalfHeight;
        bolt.line = true;
        bolt.serial = ++attack.serial;
        attack.boltPlan[slot] = {axis, offset, frame, 0.0f};
        PlaceBolt(serpent, slot);
        ++attack.boltsFired;
        char extra[160]{};
        std::snprintf(extra, sizeof(extra), "axis=%s offset=%.2f strikeIn=%.3f", AxisName(axis),
                      static_cast<double>(offset), static_cast<double>(bolt.phaseLength));
        Log("BoltCharge", tick, bolt.serial, bolt.origin, extra);
        GameSound::PlayAt(Se::BossElectricCharge, {bolt.origin.x, bolt.origin.y, bolt.origin.z});
        return;
    }
}

// 落ちた tick の当たり（1 度だけ）：枠の中のプレイヤーが、線から半分の幅の中（線の長さの中）にいれば当たり。
void Strike(Serpent& serpent, size_t slot, SerpentPlayerView& view, uint64_t tick) {
    SerpentBolt& bolt = serpent.state.bolts[slot];
    const SerpentBoltPlan& plan = serpent.attack.boltPlan[slot];
    SerpentChaseRuntime& chase = serpent.chase;
    SerpentAttackRuntime& attack = serpent.attack;
    // 枠の無い雷（追い付いた時に頭へ落ちる雷）は、見た目だけ。
    if (plan.axis == SerpentBoltAxis::None)
        return;
    const bool vertical = plan.axis == SerpentBoltAxis::Vertical;
    const Vec3 at = InFrame(plan.frame, view.center);
    // 線からの距離（縦は左右、横は上下）と、線に沿った位置（縦は上下、横は左右）が線の長さの中か。
    const float miss = view.player != nullptr ? std::fabs((vertical ? at.x : at.y) - plan.offset) : -1.0f;
    const bool along = vertical ? at.y <= serpent.boltAboveMeters && at.y >= -serpent.boltBelowMeters
                                : std::fabs(at.x) <= serpent.boltSideMeters;
    const bool near = std::fabs(at.z - plan.depth) <= kStrikeDepth;
    const bool guarded = chase.seconds - attack.lastHitSeconds < kHitGuardSeconds;
    bolt.hit = view.player != nullptr && !guarded && along && near && miss <= bolt.radius &&
               HitPlayer(serpent, view, serpent.boltDamage, bolt.origin, serpent.boltHitSlowSeconds,
                         serpent.boltHitSpeedScale);
    if (bolt.hit) {
        ++attack.boltsHit;
        attack.lastHitSeconds = chase.seconds;
        // 当てると、大蛇の逃げる速さの上限が boltRecoverSpeed だけ戻る（追い付くのが遅れる）。
        chase.fleeSpeed = std::min(chase.fleeSpeed + serpent.boltRecoverSpeed, serpent.chaseFleeSpeedStart);
    }
    char extra[220]{};
    std::snprintf(extra, sizeof(extra),
                  "axis=%s offset=%.2f hit=%d miss=%.2f half=%.2f depthOff=%.2f health=%.2f distance=%.2f flee=%.2f",
                  AxisName(plan.axis), static_cast<double>(plan.offset), static_cast<int>(bolt.hit),
                  static_cast<double>(miss), static_cast<double>(bolt.radius), static_cast<double>(at.z - plan.depth),
                  static_cast<double>(view.player != nullptr ? PlayerRules::GetHealth(*view.player) : -1.0f),
                  static_cast<double>(chase.distance), static_cast<double>(chase.fleeSpeed));
    Log("BoltStrike", tick, bolt.serial, bolt.origin, extra);
}

void StepBolts(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentState& state = serpent.state;
    for (size_t slot = 0; slot < kSerpentBoltCapacity; ++slot) {
        SerpentBolt& bolt = state.bolts[slot];
        if (bolt.phase == SerpentBoltPhase::None)
            continue;
        bolt.phaseSeconds += dt;
        switch (bolt.phase) {
        case SerpentBoltPhase::Charge:
            PlaceBolt(serpent, slot);
            if (bolt.phaseSeconds + kTiny < bolt.phaseLength)
                break;
            bolt.phase = SerpentBoltPhase::Strike;
            bolt.phaseSeconds = 0.0f;
            bolt.phaseLength = std::max(serpent.boltStrikeSeconds, dt);
            Strike(serpent, slot, view, tick);
            break;
        case SerpentBoltPhase::Strike:
            if (bolt.phaseSeconds + kTiny < bolt.phaseLength)
                break;
            bolt.phase = SerpentBoltPhase::Fade;
            bolt.phaseSeconds = 0.0f;
            bolt.phaseLength = serpent.boltFadeSeconds;
            if (bolt.phaseLength <= 0.0f)
                bolt = {};
            break;
        case SerpentBoltPhase::Fade:
            if (bolt.phaseSeconds + kTiny >= bolt.phaseLength)
                bolt = {};
            break;
        default: break;
        }
    }
}

// 溜めの光：予兆の雷のうち一番進んだもの（溜め切ったら 1 のまま）。予兆が無くなったら下げて 0 へ。
void StepCharge(Serpent& serpent, float dt) {
    SerpentAttackRuntime& attack = serpent.attack;
    float charging = -1.0f;
    for (const SerpentBolt& bolt : serpent.state.bolts) {
        if (bolt.phase == SerpentBoltPhase::Charge)
            charging = std::max(charging, VectorMath::Clamp01(bolt.phaseSeconds / std::max(bolt.phaseLength, kTiny)));
    }
    if (charging >= 0.0f)
        attack.chargeLevel = charging;
    else
        attack.chargeLevel = serpent.boltChargeFallSeconds > 0.0f
                                 ? std::max(0.0f, attack.chargeLevel - dt / serpent.boltChargeFallSeconds)
                                 : 0.0f;
    serpent.state.charge = attack.chargeLevel;
}

// 雷の幕を 1 組、delay 秒後に出すよう予約する。frame が nullptr なら、出す時に枠を取り直す（追う雷）。
// 予約の枠が無ければ予約しない。
void Queue(Serpent& serpent, float delay, uint32_t lanes, uint32_t levels, const SerpentStrikeFrame* frame,
           float charge) {
    for (SerpentVolley& volley : serpent.attack.volleys) {
        if (volley.pending)
            continue;
        volley = {};
        volley.pending = true;
        volley.atSeconds = serpent.chase.seconds + std::max(0.0f, delay);
        volley.chargeSeconds = charge;
        volley.lanes = lanes;
        volley.levels = levels;
        volley.ownFrame = frame == nullptr;
        if (frame != nullptr)
            volley.frame = *frame;
        return;
    }
}

// 予約の時刻が来た幕を出す。
void FireVolleys(Serpent& serpent, uint64_t tick) {
    const SerpentChaseRuntime& chase = serpent.chase;
    for (SerpentVolley& volley : serpent.attack.volleys) {
        if (!volley.pending || chase.seconds < volley.atSeconds)
            continue;
        volley.pending = false;
        if (!chase.lastPlayerKnown)
            continue;
        const SerpentStrikeFrame frame = volley.ownFrame ? FrameNow(serpent) : volley.frame;
        for (int lane = 0; lane < Lanes(serpent); ++lane)
            if ((volley.lanes >> lane & 1u) != 0u)
                StartBolt(serpent, frame, SerpentBoltAxis::Vertical, LaneX(serpent, lane), volley.chargeSeconds, tick);
        for (int level = 0; level < Levels(serpent); ++level)
            if ((volley.levels >> level & 1u) != 0u)
                StartBolt(serpent, frame, SerpentBoltAxis::Horizontal, LevelY(serpent, level), volley.chargeSeconds,
                          tick);
    }
}

// 全部の列・段の印。
uint32_t AllBits(int count) { return (1u << static_cast<uint32_t>(std::clamp(count, 1, 31))) - 1u; }

// 列 from から、1〜2 列離れた列（必ず動かす。端なら内側へ）。
int LaneAway(Serpent& serpent, int from) {
    const int lanes = Lanes(serpent);
    const int step = 1 + RandomInt(serpent.attack, 2);
    const bool right = Random01(serpent.attack) < 0.5f;
    int lane = from + (right ? step : -step);
    if (lane < 0 || lane >= lanes)
        lane = from + (right ? -step : step);
    return std::clamp(lane, 0, lanes - 1);
}

// 幕の、塞ぐ列：真ん中の列（プレイヤーの所）は必ず塞ぎ、1〜2 列離れた列を空ける。open が 2 なら、もう 1 列空ける。
uint32_t CurtainLanes(Serpent& serpent, int open) {
    const int lanes = Lanes(serpent);
    const int mine = lanes / 2;
    const int safe = LaneAway(serpent, mine);
    uint32_t mask = AllBits(lanes) & ~(1u << safe);
    if (open < 2)
        return mask;
    // もう 1 列：プレイヤーの列でも、もう空けた列でもない列。
    int other = RandomInt(serpent.attack, lanes - 2);
    for (int lane = 0; lane < lanes; ++lane) {
        if (lane == mine || lane == safe)
            continue;
        if (other-- == 0)
            mask &= ~(1u << lane);
    }
    return mask;
}

// 横の雷の、通す段：真ん中の段（プレイヤーの高さ）は必ず通す。count が 2 なら、もう 1 段。
uint32_t BarLevels(Serpent& serpent, int count) {
    const int levels = Levels(serpent);
    const int mine = levels / 2;
    uint32_t mask = 1u << mine;
    if (count < 2)
        return mask;
    int other = RandomInt(serpent.attack, levels - 1);
    for (int level = 0; level < levels; ++level) {
        if (level == mine)
            continue;
        if (other-- == 0)
            mask |= 1u << level;
    }
    return mask;
}

// 続けて来る幕：同じ枠の中で、空いた列が 1 つずつ同じ向きへずれていく（端で折り返す）。出し終わるまでの秒を返す。
float QueueSweep(Serpent& serpent, const SerpentStrikeFrame& frame, int count, float charge) {
    const int lanes = Lanes(serpent);
    int safe = LaneAway(serpent, lanes / 2);
    int step = safe > lanes / 2 ? 1 : -1;
    for (int index = 0; index < count; ++index) {
        Queue(serpent, static_cast<float>(index) * serpent.boltSweepGapSeconds, AllBits(lanes) & ~(1u << safe), 0u,
              &frame, charge);
        if (safe + step < 0 || safe + step >= lanes)
            step = -step;
        safe += step;
    }
    return static_cast<float>(count - 1) * serpent.boltSweepGapSeconds;
}

// ---- 霧の塊

size_t FreeMists(const SerpentState& state) {
    return static_cast<size_t>(std::count_if(std::begin(state.mists), std::end(state.mists),
                                             [](const SerpentMist& m) { return m.phase == SerpentMistPhase::None; }));
}

// 霧の塊の、今の世界の位置（枠の中で、プレイヤーの前 ahead m の断面の中）。
Vec3 MistPosition(const Serpent& serpent, const SerpentMistPlan& plan) {
    const SerpentStrikeFrame& frame = plan.frame;
    const float travelled = plan.aheadFrom > kTiny ? 1.0f - plan.ahead / plan.aheadFrom : 1.0f;
    const float settle = VectorMath::Smoothstep(travelled / std::max(serpent.mistSettleShare, 0.01f));
    const float depth = InFrame(frame, serpent.chase.lastPlayer).z + plan.ahead;
    return Add(Add(Add(frame.origin, Scale(frame.forward, depth)),
                   Scale(frame.right, VectorMath::Lerp(plan.fromX, plan.toX, settle))),
               Scale(kUp, VectorMath::Lerp(plan.fromY, plan.toY, settle)));
}

// 霧の塊を吐く：プレイヤーの飛ぶ線から 1〜2 列離れた列から、外へ 1 列ずつ並べる（横へ動きながら吸っていく）。
void StartMists(Serpent& serpent, const SerpentStrikeFrame& frame, uint64_t tick) {
    SerpentState& state = serpent.state;
    SerpentAttackRuntime& attack = serpent.attack;
    const int low = std::max(1, std::min(serpent.mistCountMin, serpent.mistCountMax));
    const int high = std::max(low, std::max(serpent.mistCountMin, serpent.mistCountMax));
    const int count = std::min(low + RandomInt(attack, high - low + 1), static_cast<int>(FreeMists(state)));
    const int lanes = Lanes(serpent);
    int lane = LaneAway(serpent, lanes / 2);
    const int step = lane > lanes / 2 ? 1 : -1;
    // 吐く所：プレイヤーの前にある体の点のうち、いちばん先の所（遠すぎない所）の背の上。枠の中のその位置から、
    // すれ違う列・段へ寄って来る。前に体が無い時（大蛇が横や後ろにいる）は、前の決まった所から来る。
    const float far = std::max(serpent.mistSpawnAheadMax, kMistMinAhead);
    Vec3 back{0.0f, 0.0f, kMistMinAhead};
    bool found = false;
    for (size_t index = 0; index < state.spineCount; ++index) {
        const Vec3 at = InFrame(frame, state.spine[index].position);
        if (at.z >= kMistMinAhead && at.z <= far && (!found || at.z > back.z)) {
            back = at;
            found = true;
        }
    }
    const float ahead = back.z;
    int made = 0;
    for (size_t slot = 0; slot < kSerpentMistCapacity && made < count; ++slot) {
        SerpentMist& mist = state.mists[slot];
        if (mist.phase != SerpentMistPhase::None)
            continue;
        const float meet =
            std::max(0.1f, serpent.mistMeetSeconds + static_cast<float>(made) * serpent.mistMeetStepSeconds);
        SerpentMistPlan& plan = attack.mistPlan[slot];
        plan = {};
        plan.frame = frame;
        plan.ahead = plan.aheadFrom = ahead;
        plan.aheadSpeed = ahead / meet;
        plan.fromX = back.x;
        plan.fromY = found ? back.y + state.bodyRadius + serpent.mistRadius : 0.0f;
        plan.toX = LaneX(serpent, std::clamp(lane, 0, lanes - 1));
        plan.toY = LevelY(serpent, RandomInt(attack, Levels(serpent)));
        mist = {};
        mist.phase = SerpentMistPhase::Fly;
        mist.position = MistPosition(serpent, plan);
        mist.radius = serpent.mistRadius;
        mist.serial = ++attack.serial;
        ++attack.mistsSpawned;
        ++made;
        char extra[160]{};
        std::snprintf(extra, sizeof(extra), "meet=%.2f ahead=%.1f to=(%.2f,%.2f) count=%d", static_cast<double>(meet),
                      static_cast<double>(ahead), static_cast<double>(plan.toX), static_cast<double>(plan.toY), count);
        Log("MistSpawn", tick, mist.serial, mist.position, extra);
        lane += step;
    }
}

// 吸い込みの扇の中か：口からの距離が届き、口の向きからの方角（水平）が扇の片側の角度より小さい。高さの差は問わない
// （塊は上や下から来る。口は地面の霧を吸うために下を向いているので、立体の角度で測ると上から来る塊を捕まえられない）。
// 真上・真下（水平の距離が mistCatchOverheadMeters より短い）は方角が決まらないので、入っている扱いにする。
bool InFan(const Serpent& serpent, const Gourd& gourd, Vec3 position) {
    const Vec3 to = Difference(position, GourdRules::GetMouthPosition(gourd));
    if (Length(to) > serpent.mistCatchRange)
        return false;
    const Vec3 flatTo{to.x, 0.0f, to.z};
    const Vec3 flatAim{gourd.aimDirection.x, 0.0f, gourd.aimDirection.z};
    const float reach = Length(flatTo);
    const float aim = Length(flatAim);
    if (reach <= std::max(serpent.mistCatchOverheadMeters, kTiny) || aim <= kTiny)
        return true;
    const float cosine = Dot(flatTo, flatAim) / (reach * aim);
    return cosine >= std::cos(serpent.mistCatchFanDegrees * VectorMath::kRadiansPerDegree);
}

void EnterMist(SerpentMist& mist, SerpentMistPhase phase) {
    mist.phase = phase;
    mist.phaseSeconds = 0.0f;
}

// 飛ぶ塊の 1 tick：枠の中の位置を進め、吸い込みに捕まる・プレイヤーに当たって弾ける・後ろへ過ぎて薄れる。
void StepFlying(Serpent& serpent, size_t slot, SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentMist& mist = serpent.state.mists[slot];
    SerpentMistPlan& plan = serpent.attack.mistPlan[slot];
    SerpentAttackRuntime& attack = serpent.attack;
    plan.ahead -= plan.aheadSpeed * dt;
    // プレイヤーがいない間は、今の速度のまま漂わせる。
    const Vec3 before = mist.position;
    const bool known = serpent.chase.lastPlayerKnown;
    mist.position = known ? MistPosition(serpent, plan) : Add(mist.position, Scale(mist.velocity, dt));
    if (known && dt > 0.0f)
        mist.velocity = Scale(Difference(mist.position, before), 1.0f / dt);
    // ひょうたんが満ちていても吸える（霧は増えないが、大蛇へは近づく。満ちている間だけ塊が素通りすると、吸えるのか
    // 分からなくなる）。
    if (view.gourd != nullptr && GourdRules::IsAbsorbing(*view.gourd) && InFan(serpent, *view.gourd, mist.position)) {
        EnterMist(mist, SerpentMistPhase::Pulled);
        mist.pull = 0.0f;
        mist.pullFrom = mist.position;
        Log("MistPulled", tick, mist.serial, mist.position, "");
        return;
    }
    if (view.player != nullptr &&
        Length(Difference(view.center, mist.position)) <= mist.radius + serpent.mistPlayerRadius) {
        const bool hit = HitPlayer(serpent, view, serpent.mistDamage, mist.position, serpent.mistHitSlowSeconds,
                                   serpent.mistHitSpeedScale);
        EnterMist(mist, SerpentMistPhase::Burst);
        mist.velocity = Scale(view.velocity, 0.3f);
        ++attack.mistsBurst;
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "hit=%d health=%.2f", static_cast<int>(hit),
                      static_cast<double>(PlayerRules::GetHealth(*view.player)));
        Log("MistBurst", tick, mist.serial, mist.position, extra);
        return;
    }
    if (plan.ahead <= -serpent.mistPassMeters) {
        EnterMist(mist, SerpentMistPhase::Fade);
        ++attack.mistsFaded;
        Log("MistFade", tick, mist.serial, mist.position, "");
    }
}

// 引き込まれる塊の 1 tick：引き込み始めの所から、ひょうたんの口へ。入りきったら霧を足し、大蛇の逃げる速さの上限を
// 下げる。
void StepPulled(Serpent& serpent, SerpentMist& mist, SerpentPlayerView& view, float dt, uint64_t tick) {
    if (view.gourd == nullptr) {
        EnterMist(mist, SerpentMistPhase::Fade);
        return;
    }
    Gourd& gourd = *view.gourd;
    mist.pull = VectorMath::Clamp01(mist.phaseSeconds / std::max(serpent.mistPullSeconds, kTiny));
    const Vec3 before = mist.position;
    mist.position =
        VectorMath::Lerp(mist.pullFrom, GourdRules::GetMouthPosition(gourd), VectorMath::Smoothstep(mist.pull));
    mist.velocity = dt > 0.0f ? Scale(Difference(mist.position, before), 1.0f / dt) : Vec3{};
    GourdRules::NotifySwallowing(gourd);
    GourdRules::NotePull(gourd, mist.pull);
    if (mist.pull < 1.0f)
        return;
    const float added = GourdRules::AddSmoke(gourd, serpent.mistSmoke);
    GourdRules::NotifyCatch(gourd, 1, false, false);
    EnterMist(mist, SerpentMistPhase::Absorbed);
    ++serpent.attack.mistsAbsorbed;
    SerpentChaseRuntime& chase = serpent.chase;
    chase.fleeSpeed = std::max(chase.fleeSpeed - serpent.mistTireSpeed,
                               std::min(serpent.chaseFleeSpeedEnd, serpent.chaseFleeSpeedStart));
    char extra[120]{};
    std::snprintf(extra, sizeof(extra), "added=%.2f smoke=%.2f distance=%.2f flee=%.2f", static_cast<double>(added),
                  static_cast<double>(GourdRules::GetSmoke(gourd)), static_cast<double>(chase.distance),
                  static_cast<double>(chase.fleeSpeed));
    Log("MistAbsorbed", tick, mist.serial, mist.position, extra);
}

void StepMists(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentState& state = serpent.state;
    for (size_t slot = 0; slot < kSerpentMistCapacity; ++slot) {
        SerpentMist& mist = state.mists[slot];
        if (mist.phase == SerpentMistPhase::None)
            continue;
        // 入りきった塊は、その tick だけ見せて消す。
        if (mist.phase == SerpentMistPhase::Absorbed) {
            mist = {};
            continue;
        }
        mist.phaseSeconds += dt;
        switch (mist.phase) {
        case SerpentMistPhase::Fly: StepFlying(serpent, slot, view, dt, tick); break;
        case SerpentMistPhase::Pulled: StepPulled(serpent, mist, view, dt, tick); break;
        case SerpentMistPhase::Burst:
        case SerpentMistPhase::Fade: {
            mist.position = Add(mist.position, Scale(mist.velocity, dt));
            const float hold =
                mist.phase == SerpentMistPhase::Burst ? serpent.mistBurstSeconds : serpent.mistFadeSeconds;
            if (mist.phaseSeconds >= hold)
                mist = {};
            break;
        }
        default: break;
        }
    }
}

// ---- 選び方

struct PatternName {
    const char* name;
    Pattern pattern;
};
constexpr PatternName kPatternNames[] = {{"Curtain", Pattern::Curtain}, {"Bars", Pattern::Bars},
                                         {"Sweep", Pattern::Sweep},     {"Cross", Pattern::Cross},
                                         {"Aimed", Pattern::Aimed},     {"Mist", Pattern::Mist}};

const char* NameOf(Pattern pattern) {
    for (const PatternName& entry : kPatternNames)
        if (entry.pattern == pattern)
            return entry.name;
    return "Unknown";
}

// 確かめ用の指定（testAttack）があれば、その攻撃。
bool Named(const Serpent& serpent, Pattern& out) {
    for (const PatternName& entry : kPatternNames) {
        if (serpent.testAttack == entry.name) {
            out = entry.pattern;
            return true;
        }
    }
    return false;
}

// 雷の攻撃を、追い上げの段ごとの割合で選ぶ。
Pattern ChooseBolt(Serpent& serpent, Tier tier) {
    const float roll = Random01(serpent.attack);
    switch (tier) {
    case Tier::Far: return roll < 0.6f ? Pattern::Curtain : Pattern::Bars;
    case Tier::Mid:
        if (roll < 0.3f)
            return Pattern::Curtain;
        if (roll < 0.5f)
            return Pattern::Bars;
        return roll < 0.75f ? Pattern::Sweep : Pattern::Aimed;
    case Tier::Near:
        if (roll < 0.35f)
            return Pattern::Cross;
        if (roll < 0.7f)
            return Pattern::Sweep;
        return roll < 0.85f ? Pattern::Aimed : Pattern::Curtain;
    }
    return Pattern::Curtain;
}

// 次の攻撃：確かめ用の指定 → 霧が少なければ霧 → 霧の割合（続けては選ばない）→ 雷（前と同じなら 1 度だけ選び直す）。
Pattern Choose(Serpent& serpent, const SerpentPlayerView& view, Tier tier) {
    SerpentAttackRuntime& attack = serpent.attack;
    Pattern pattern = Pattern::Curtain;
    if (Named(serpent, pattern))
        return pattern;
    const bool lastMist = attack.lastPattern == static_cast<int>(Pattern::Mist);
    if (!lastMist && view.gourd != nullptr) {
        const float capacity = GourdRules::GetCapacity(*view.gourd);
        if (capacity > 0.0f && GourdRules::GetSmoke(*view.gourd) < serpent.attackMistGuaranteeFraction * capacity)
            return Pattern::Mist;
    }
    if (!lastMist && Random01(attack) < serpent.attackMistChance)
        return Pattern::Mist;
    pattern = ChooseBolt(serpent, tier);
    if (static_cast<int>(pattern) == attack.lastPattern)
        pattern = ChooseBolt(serpent, tier);
    return pattern;
}

// 攻撃を出す。出し終わるまでの秒（続けて来る幕・追う雷の分）を返す。
float Launch(Serpent& serpent, const SerpentPlayerView& view, uint64_t tick) {
    SerpentAttackRuntime& attack = serpent.attack;
    const Tier tier = TierOf(serpent);
    const float progress = SerpentChaseRules::Progress(serpent);
    const float charge = VectorMath::Lerp(serpent.boltChargeSeconds, serpent.boltChargeNearSeconds, progress);
    Pattern pattern = Choose(serpent, view, tier);
    if (pattern == Pattern::Mist && FreeMists(serpent.state) == 0)
        pattern = Pattern::Curtain;
    // 攻撃の始めに吠える（見た目が頭の光に使う）。
    serpent.state.roarSeconds = 0.0f;
    attack.lastPattern = static_cast<int>(pattern);
    GameLog::InfoBounded<240>(
        "Serpent", "Attack tick=%llu pattern=%s tier=%d progress=%.2f seconds=%.3f distance=%.2f flee=%.2f charge=%.2f",
        static_cast<unsigned long long>(tick), NameOf(pattern), static_cast<int>(tier), static_cast<double>(progress),
        static_cast<double>(serpent.chase.seconds), static_cast<double>(serpent.chase.distance),
        static_cast<double>(serpent.chase.fleeSpeed), static_cast<double>(charge));
    const SerpentStrikeFrame frame = FrameNow(serpent);
    const int repeat = tier == Tier::Near ? kRepeatNear : kRepeatMid;
    switch (pattern) {
    case Pattern::Curtain:
        Queue(serpent, 0.0f, CurtainLanes(serpent, tier == Tier::Far ? 2 : 1), 0u, &frame, charge);
        return 0.0f;
    case Pattern::Bars:
        Queue(serpent, 0.0f, 0u, BarLevels(serpent, tier == Tier::Far ? 1 : 2), &frame, charge);
        return 0.0f;
    case Pattern::Sweep: return QueueSweep(serpent, frame, repeat, charge);
    case Pattern::Cross:
        Queue(serpent, 0.0f, CurtainLanes(serpent, 2), BarLevels(serpent, 1), &frame, charge);
        return 0.0f;
    case Pattern::Aimed:
        // 出すたびに枠を取り直すので、その時のプレイヤーの所（真ん中の列）へ落ちる。
        for (int index = 0; index < repeat; ++index)
            Queue(serpent, static_cast<float>(index) * serpent.boltSweepGapSeconds, 1u << (Lanes(serpent) / 2), 0u,
                  nullptr, charge);
        return static_cast<float>(repeat - 1) * serpent.boltSweepGapSeconds;
    case Pattern::Mist: {
        const auto& head = serpent.state.headPosition;
        GameSound::PlayAt(Se::BossBreathDarkSmoke, {head.x, head.y, head.z});
        StartMists(serpent, frame, tick);
        if (tier != Tier::Far && Random01(attack) < kMistBarsChance)
            Queue(serpent, kMistBarsDelay, 0u, BarLevels(serpent, 1), nullptr, charge);
        return 0.0f;
    }
    }
    return 0.0f;
}

void Schedule(Serpent& serpent, float delay) {
    serpent.attack.nextSeconds = serpent.chase.seconds + std::max(0.0f, delay);
    serpent.attack.scheduled = true;
}

} // namespace

void Reset(Serpent& serpent) {
    serpent.attack = {};
    serpent.attack.random = static_cast<uint32_t>(std::max(1, serpent.attackSeed));
    for (SerpentBolt& bolt : serpent.state.bolts)
        bolt = {};
    for (SerpentMist& mist : serpent.state.mists)
        mist = {};
    serpent.state.charge = 0.0f;
}

void StrikeHead(Serpent& serpent, uint64_t tick) {
    SerpentState& state = serpent.state;
    SerpentAttackRuntime& attack = serpent.attack;
    const Vec3 side = VectorMath::Normalize(VectorMath::Cross(state.headForward, kUp), {1.0f, 0.0f, 0.0f});
    int made = 0;
    for (size_t slot = 0; slot < kSerpentBoltCapacity && made < kCaughtBolts; ++slot) {
        SerpentBolt& bolt = state.bolts[slot];
        if (bolt.phase != SerpentBoltPhase::None)
            continue;
        // 空の別々の所から、頭へ集まって落ちる。予兆を少しずつずらして、続けて落とす。
        const float spread = (static_cast<float>(made) - 0.5f * static_cast<float>(kCaughtBolts - 1)) * kCaughtSpread;
        bolt = {};
        bolt.phase = SerpentBoltPhase::Charge;
        bolt.phaseLength = kCaughtFirstSeconds + static_cast<float>(made) * kCaughtGapSeconds;
        bolt.target = state.headPosition;
        bolt.origin = Add(Add(state.headPosition, Scale(side, spread)), Vec3{0.0f, kCaughtHeight, 0.0f});
        bolt.radius = state.bodyRadius * kCaughtBurstScale;
        bolt.serial = ++attack.serial;
        attack.boltPlan[slot] = {};
        ++made;
        Log("CaughtBolt", tick, bolt.serial, bolt.target, "");
    }
}

bool AddShowBolt(Serpent& serpent, Vec3 origin, Vec3 target, float radius, float charge, uint64_t tick) {
    SerpentState& state = serpent.state;
    SerpentAttackRuntime& attack = serpent.attack;
    for (size_t slot = 0; slot < kSerpentBoltCapacity; ++slot) {
        SerpentBolt& bolt = state.bolts[slot];
        if (bolt.phase != SerpentBoltPhase::None)
            continue;
        bolt = {};
        bolt.phase = SerpentBoltPhase::Charge;
        bolt.phaseLength = std::max(charge, 0.05f);
        bolt.origin = origin;
        bolt.target = target;
        bolt.radius = std::max(radius, 0.0f);
        bolt.serial = ++attack.serial;
        attack.boltPlan[slot] = {};
        attack.boltPlan[slot].pinned = true;
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "strikeIn=%.3f radius=%.2f", static_cast<double>(bolt.phaseLength),
                      static_cast<double>(bolt.radius));
        Log("ShowBolt", tick, bolt.serial, target, extra);
        return true;
    }
    return false;
}

void MarkQuiet(Serpent& serpent, uint32_t serial) {
    for (SerpentBolt& bolt : serpent.state.bolts)
        if (bolt.phase != SerpentBoltPhase::None && bolt.serial == serial)
            bolt.quiet = true;
}

bool InCatchFan(const Serpent& serpent, const Gourd& gourd, Vec3 position) { return InFan(serpent, gourd, position); }

void StepShow(Serpent& serpent, float dt, uint64_t tick) {
    // 演出の雷は枠を持たないので、落ちた tick の当たりは見ない（プレイヤーは渡さない）。
    SerpentPlayerView none;
    StepBolts(serpent, none, dt, tick);
    StepCharge(serpent, dt);
}

void Step(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentAttackRuntime& attack = serpent.attack;
    const SerpentChaseRuntime& chase = serpent.chase;
    FireVolleys(serpent, tick);
    StepBolts(serpent, view, dt, tick);
    StepMists(serpent, view, dt, tick);
    StepCharge(serpent, dt);
    // 追う段で、雲に乗って付いて来ている間だけ出す（来ていなければ、間合いが来たまま待つ）。大蛇の方から向かって
    // 来る間は、新しい攻撃を出さない（出ている雷・霧は、そのまま終わらせる）。
    if (chase.stage != SerpentChaseStage::Running) {
        attack.scheduled = false;
        return;
    }
    if (!attack.scheduled)
        Schedule(serpent, serpent.chaseFirstAttackSeconds);
    if (chase.forcing || chase.seconds < attack.nextSeconds || !SerpentChaseRules::Following(serpent, view))
        return;
    const float busy = Launch(serpent, view, tick);
    const float interval =
        VectorMath::Lerp(serpent.attackIntervalFar, serpent.attackIntervalNear, SerpentChaseRules::Progress(serpent));
    const float jitter = std::clamp(serpent.attackIntervalJitter, 0.0f, 0.9f);
    Schedule(serpent, busy + interval * (1.0f + jitter * (2.0f * Random01(attack) - 1.0f)));
    // 確かめ用の数を 1 行で残す（攻撃のたび）。
    GameLog::InfoBounded<200>("Serpent",
                              "AttackCount tick=%llu boltsFired=%d boltsHit=%d mists=%d absorbed=%d burst=%d faded=%d "
                              "next=%.3f",
                              static_cast<unsigned long long>(tick), attack.boltsFired, attack.boltsHit,
                              attack.mistsSpawned, attack.mistsAbsorbed, attack.mistsBurst, attack.mistsFaded,
                              static_cast<double>(attack.nextSeconds));
}

} // namespace Project_TD2_2::SerpentAttacks
