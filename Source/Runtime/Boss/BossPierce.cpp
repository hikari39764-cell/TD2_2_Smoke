#include "BossPierce.h"
#include "../Common/GameSound.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "BossBurnMarks.h"
#include "BossMath.h"
#include "BossMoveExecutor.h"
#include "BossMoveExecutorInternal.h"
#include "BossPose.h"
#include "BossRules.h"
#include "BossWaves.h"
#include "../Common/FieldValues.h"

namespace Project_TD2_2 {
namespace {
using namespace BossMath;
using namespace BossMoveExecutorDetail;

// これより短い道のり (m) は、クリップが動いていないとみなす（曲線を使わず一定の速さで駆ける）。
constexpr float kStillPath = 0.01f;
// 駆ける速さ（倍）の下限・上限（項目の範囲と同じ。0 や負で時計が止まらないように）。
constexpr float kMinDashRate = 0.5f;
constexpr float kMaxDashRate = 4.0f;

// クリップの水平の動きの、frame F の所（点の間は補間、端の外は端の値）。
BossRootSample SampleAt(const std::vector<BossRootSample>& curve, float frame) {
    if (curve.empty())
        return {};
    if (frame <= curve.front().frame)
        return curve.front();
    for (size_t k = 1; k < curve.size(); ++k) {
        const BossRootSample& b = curve[k];
        if (frame <= b.frame) {
            const BossRootSample& a = curve[k - 1];
            const float u = b.frame > a.frame ? (frame - a.frame) / (b.frame - a.frame) : 1.0f;
            return {frame, Lerp(a.forward, b.forward, u), Lerp(a.right, b.right, u), Lerp(a.path, b.path, u)};
        }
    }
    return curve.back();
}

// 駆け終える F：向きを決めた F から先で、いったん進み始めた後、次の pierceSettleFrames F の進みが、決めた F から
// クリップの終わりまでの道のりの pierceSettlePercent % より小さくなる最初の点（無ければクリップの終わり）。
// 決めた直後がまだ止まっていても、そこで終えない。
int SettleFrame(const Boss& boss, const std::vector<BossRootSample>& curve, int lockFrame) {
    const float total = curve.back().path - SampleAt(curve, static_cast<float>(lockFrame)).path;
    const float limit = total * std::max(0.0f, boss.pierceSettlePercent) * 0.01f;
    const float window = static_cast<float>(std::max(1, boss.pierceSettleFrames));
    bool moving = false;
    for (const BossRootSample& sample : curve) {
        if (sample.frame < static_cast<float>(lockFrame))
            continue;
        const float gain = SampleAt(curve, sample.frame + window).path - sample.path;
        if (gain >= limit)
            moving = true;
        else if (moving)
            return static_cast<int>(std::lround(sample.frame));
    }
    return static_cast<int>(std::lround(curve.back().frame));
}

// from から direction（水平の長さ 1）へ、動ける範囲（戦場の円）を出ずに進める長さ (m)。
float ArenaRoom(const Boss& boss, Vec3 from, Vec3 direction) {
    const Vec3 center = ToGP(boss.arenaCenter);
    const float x = from.x - center.x, z = from.z - center.z;
    const float along = x * direction.x + z * direction.z;
    const float inside = along * along - (x * x + z * z - boss.arenaRadius * boss.arenaRadius);
    return inside > 0.0f ? std::max(0.0f, -along + std::sqrt(inside)) : 0.0f;
}

// 体を回す角度（rad）：クリップの中で駆ける向き（体の正面から右へ θ）を、プレイヤーへの向きに合わせる。体の向きを
// yaw + θ にすると、右へ θ ずれた駆ける向きがちょうど yaw になる（右は −X、yaw は +X へ増える）。
float AlignSpin(const Boss& boss) { return boss.pierceAlignTravel ? boss.pierce.travelAngle : 0.0f; }

// 駆ける進み（0〜1）。クリップの曲線があれば、決めた F から駆け終える F までの道のりに対する割合。now は技の時計の
// F に、倍で流した端数を足したもの（見た目のクリップと同じ所）。
float DashProgress(const BossPierceState& state, const BossMove& move, float now) {
    const float lock = static_cast<float>(state.lockFrame);
    const float endFrame = static_cast<float>(state.endFrame);
    if (now >= endFrame)
        return 1.0f;
    if (!state.curve)
        return endFrame > lock ? std::clamp((now - lock) / (endFrame - lock), 0.0f, 1.0f) : 1.0f;
    const float start = SampleAt(move.rootMotion, lock).path;
    const float end = SampleAt(move.rootMotion, endFrame).path;
    const float at = SampleAt(move.rootMotion, now).path;
    return end > start ? std::clamp((at - start) / (end - start), 0.0f, 1.0f) : 1.0f;
}

void Lock(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    BossPierceState& state = boss.pierce;
    state.rate = std::clamp(move.dashRate > 0.0f ? move.dashRate : boss.pierceDashRate, kMinDashRate, kMaxDashRate);
    state.clock = 0.0f;
    const Vec3 forward = Forward(boss.yaw);
    const Vec3 offset = frame.player != nullptr ? Sub(PlayerGround(frame), boss.ground) : Vec3{};
    const float distance = FlatLength(offset);
    const float shortest = std::max(0.0f, boss.pierceMinDistance);
    const float wanted =
        std::clamp(distance + boss.pierceOvershoot, shortest, std::max(shortest, boss.pierceMaxDistance));
    state.locked = true;
    state.dashing = true;
    state.direction = FlatNormalize(offset, forward);
    state.length = std::min(wanted, ArenaRoom(boss, boss.ground, state.direction));
    state.shortened = wanted - state.length;
    state.from = boss.ground;
    state.to = Add(boss.ground, Mul(state.direction, state.length));
    state.trailFrom = boss.ground;
    state.spin = AlignSpin(boss);
    boss.yaw = YawOf(state.direction);
    boss.spin = state.spin;
    // 向きを決めたら、前隙の向き直り・振りの追尾は止める。斬撃は決めた時のプレイヤーへ放つ（高さの狙いも動かさない）。
    boss.aimFrozen = true;
    boss.aimPoint = frame.player != nullptr ? frame.playerCenter : Add(boss.ground, forward);
    // 駆ける時間（秒）と平均の速さ (m/s)：決めた F から駆け終える F までを、速さの倍で流した長さ。
    const float seconds = static_cast<float>(state.endFrame - state.lockFrame) / state.rate * frame.dt;
    const float speed = seconds > 0.0f ? state.length / seconds : 0.0f;
    GameSound::PlayAt(Se::BossDash, {boss.ground.x, boss.ground.y, boss.ground.z});
    LogExtra<384>(boss, "PierceLock",
                  "dir=(%.3f,%.3f) playerDistance=%.3f length=%.3f shortened=%.3f travel=%.1f spin=%.1f "
                  "lockFrame=%d endFrame=%d curve=%d rate=%.2f seconds=%.3f speed=%.2f",
                  static_cast<double>(state.direction.x), static_cast<double>(state.direction.z),
                  static_cast<double>(distance), static_cast<double>(state.length),
                  static_cast<double>(state.shortened), static_cast<double>(state.travelAngle / kRadiansPerDegree),
                  static_cast<double>(state.spin / kRadiansPerDegree), state.lockFrame, state.endFrame,
                  static_cast<int>(state.curve), static_cast<double>(state.rate), static_cast<double>(seconds),
                  static_cast<double>(speed));
}

// 駆けている体がプレイヤーに触れたか（前の tick の所からいまの所までの線で見る）。触れたら一度だけ当てる
// （転がりの無敵で抜けられても、その技ではもう当てない）。動いていない tick（駆け出す前の溜め）は当てない。
void HitBody(BossFrame& frame, const BossMove& move, Vec3 before) {
    Boss& boss = frame.boss;
    BossPierceState& state = boss.pierce;
    if (state.bodyChecked || !(boss.pierceBodyHitRadius > 0.0f) || frame.player == nullptr ||
        !(FlatLength(Sub(boss.ground, before)) > 0.0f))
        return;
    const Vec3 player = PlayerGround(frame);
    const Vec3 from{before.x, player.y, before.z};
    const Vec3 to{boss.ground.x, player.y, boss.ground.z};
    if (SegmentDistance(from, to, player, player) > boss.pierceBodyHitRadius + boss.playerHitRadius)
        return;
    state.bodyChecked = true;
    // 駆ける向きのまま飛ばすと、ボスが止まる所にプレイヤーが落ちて重なる。プレイヤーのいる側へ開いて脇へ弾く。
    const Vec3 d = state.direction;
    Vec3 side{-d.z, 0.0f, d.x};
    if ((player.x - from.x) * side.x + (player.z - from.z) * side.z < 0.0f)
        side = Mul(side, -1.0f);
    const float angle = boss.pierceBodyHitSideAngle * kRadiansPerDegree;
    const Vec3 away = Add(Mul(d, std::cos(angle)), Mul(side, std::sin(angle)));
    // 威力・吹っ飛びの距離は表の一撃目の値。体の当たりは火の刃ではないので燃え移らない。
    state.bodyHit =
        BossWaves::HitPlayer(frame, BossMoveTable::Strike(move, 0).damage, away, true, boss.move, 0, "body", false);
}

// 止まった所でプレイヤーと重なっていれば、駆けた向きへ押し出して、押した長さ (m) を返す。通り抜けの間は体が重なった
// ままなので、通り抜けが終わった次の tick に押し返し合わないようにする。
float PushClear(BossFrame& frame) {
    Boss& boss = frame.boss;
    if (frame.player == nullptr || !boss.piercePassThrough)
        return 0.0f;
    const Vec3 d = boss.pierce.direction;
    const Vec3 gap = Sub(boss.ground, PlayerGround(frame));
    const float clear = boss.bodyRadius + boss.playerHitRadius + boss.pierceStopClearance;
    const float along = gap.x * d.x + gap.z * d.z;
    const float inside = gap.x * gap.x + gap.z * gap.z - clear * clear;
    if (inside >= 0.0f)
        return 0.0f;
    const float push = -along + std::sqrt(along * along - inside);
    Vec3 at = Add(boss.ground, Mul(d, push));
    BossMoveExecutor::ClampToArena(boss, at);
    const float moved = FlatLength(Sub(at, boss.ground));
    boss.ground = at;
    return moved;
}

void Finish(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    BossPierceState& state = boss.pierce;
    state.progress = 1.0f;
    const float pushed = PushClear(frame);
    BossBurnMarks::PierceMoved(frame, move, state.trailFrom, boss.ground);
    state.trailFrom = boss.ground;
    BossBurnMarks::PierceLanded(boss, move, state.from, boss.ground);
    // 回していた体の向きを向きへ移す（後隙・次の技で回しを 0 に戻しても、見える体が跳ばない）。ここから向きは
    // 次の技まで動かさない。
    boss.yaw = WrapPi(boss.yaw + state.spin);
    boss.spin = 0.0f;
    state.spin = 0.0f;
    state.dashing = false;
    state.clock = 0.0f;
    state.ended = true;
    const float playerDistance = frame.player != nullptr ? FlatLength(Sub(PlayerGround(frame), boss.ground)) : -1.0f;
    LogExtra<320>(boss, "PierceEnd",
                  "stop=(%.3f,%.3f) planned=(%.3f,%.3f) travelled=%.3f pushed=%.3f playerDistance=%.3f bodyHit=%d "
                  "bodyTouched=%d",
                  static_cast<double>(boss.ground.x), static_cast<double>(boss.ground.z),
                  static_cast<double>(state.to.x), static_cast<double>(state.to.z),
                  static_cast<double>(FlatLength(Sub(boss.ground, state.from))), static_cast<double>(pushed),
                  static_cast<double>(playerDistance), static_cast<int>(state.bodyHit),
                  static_cast<int>(state.bodyChecked));
}

} // namespace

void BossPierce::Begin(Boss& boss, const BossMove& move) {
    BossPierceState& state = boss.pierce;
    state = {};
    if (move.type != BossMoveType::Pierce)
        return;
    state.active = true;
    // 表の「追尾を止める F」は、貫通の型では技を始めてからの F（クリップの F）。空欄は前隙の終わり。
    state.lockFrame = move.trackStopFrames > 0 ? move.trackStopFrames : move.pre;
    const std::vector<BossRootSample>& curve = move.rootMotion;
    if (curve.size() >= 2) {
        const BossRootSample lock = SampleAt(curve, static_cast<float>(state.lockFrame));
        if (curve.back().path - lock.path > kStillPath) {
            state.curve = true;
            state.endFrame = std::max(state.lockFrame + 1, SettleFrame(boss, curve, state.lockFrame));
            const BossRootSample end = SampleAt(curve, static_cast<float>(state.endFrame));
            state.travelAngle = std::atan2(end.right - lock.right, end.forward - lock.forward);
        }
    }
    if (!state.curve)
        state.endFrame = state.lockFrame + std::max(1, boss.pierceFallbackFrames);
}

void BossPierce::Stop(Boss& boss) {
    BossPierceState& state = boss.pierce;
    if (!state.active)
        return;
    if (state.dashing)
        LogExtra<192>(boss, "PierceCut", "at=(%.3f,%.3f) progress=%.3f", static_cast<double>(boss.ground.x),
                      static_cast<double>(boss.ground.z), static_cast<double>(state.progress));
    boss.yaw = WrapPi(boss.yaw + state.spin);
    boss.spin = 0.0f;
    state = {};
}

void BossPierce::Step(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    BossPierceState& state = boss.pierce;
    if (!state.active || state.ended || move.type != BossMoveType::Pierce)
        return;
    const int now = BossPose::MoveFrame(boss, move);
    if (!state.locked) {
        // 向きを決める前の pierceAlignLeadFrames F で、駆ける向きがプレイヤーへ向くように体を回していく
        // （決める F で一度に回すと、体が跳んで見える）。
        const int lead = std::max(0, boss.pierceAlignLeadFrames);
        const float share = lead > 0 ? Smooth(Share(now - (state.lockFrame - lead), lead)) : 0.0f;
        state.spin = AlignSpin(boss) * share;
        boss.spin = state.spin;
        if (now < state.lockFrame)
            return;
        Lock(frame, move);
    }
    const Vec3 before = boss.ground;
    state.progress = DashProgress(state, move, static_cast<float>(now) + state.clock);
    const Vec3 at = Add(state.from, Mul(state.direction, state.length * state.progress));
    boss.ground = {at.x, boss.ground.y, at.z};
    HitBody(frame, move, before);
    if (now >= state.endFrame) {
        Finish(frame, move);
        return;
    }
    BossBurnMarks::PierceMoved(frame, move, state.trailFrom, boss.ground);
    state.trailFrom = boss.ground;
}

int BossPierce::Advance(Boss& boss) {
    BossPierceState& state = boss.pierce;
    if (!state.active || !state.dashing)
        return 1;
    state.clock += state.rate;
    const int step = static_cast<int>(std::floor(state.clock));
    state.clock -= static_cast<float>(step);
    return step;
}

float BossPierce::ClockFraction(const Boss& boss) {
    return boss.pierce.active && boss.pierce.dashing ? boss.pierce.clock : 0.0f;
}

float BossPierce::ClockRate(const Boss& boss) {
    return boss.pierce.active && boss.pierce.dashing ? boss.pierce.rate : 1.0f;
}

float BossPierce::TurnRate(const Boss& boss, const BossMove& move) {
    return move.homing > 0.0f ? move.homing : boss.preTurnRate;
}

bool BossPierce::PassesThrough(const Boss& boss) { return boss.piercePassThrough && boss.pierce.dashing; }

bool BossPierce::HoldsCombo(const Boss& boss) {
    if (!boss.pierceComboAfterClip || boss.state != BossState::Act || boss.requestedMove < 0 || !boss.requestedAsCombo)
        return false;
    const BossMove* move = BossRules::GetMove(boss, boss.move);
    return move != nullptr && move->type == BossMoveType::Pierce;
}

} // namespace Project_TD2_2
