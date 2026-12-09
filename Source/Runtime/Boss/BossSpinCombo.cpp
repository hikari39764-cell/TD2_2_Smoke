#include "BossSpinCombo.h"
#include "../Common/GameSound.h"

#include <algorithm>
#include <cmath>

#include "BossDetonation.h"
#include "BossMath.h"
#include "BossMoveExecutorInternal.h"
#include "BossPose.h"

namespace Project_TD2_2 {
namespace {
using namespace BossMath;
using namespace BossMoveExecutorDetail;

// いま狙っている刀と、その刀の当たりの窓が始まるまでの tick（窓の間は 0）。
struct SpinAim {
    int cut = 0;
    int toWindow = 0;
    bool swinging = false;
    // 当たりの窓に入って何 F 目か（窓の外は 0）。
    int tIn = 0;
};

SpinAim AimOf(const Boss& boss, const BossMove& move) {
    SpinAim aim;
    if (boss.phase == BossActPhase::Pre) {
        aim.toWindow = RemainingPreFrames(boss, move);
        return aim;
    }
    if (boss.phase != BossActPhase::Act) {
        aim.cut = move.hitCount;
        return aim;
    }
    // Progress の hitIndex は通り過ぎた当たりの数：窓の間はその刀、刀と刀の間は次の刀。
    const BossSegmentProgress g = BossPose::Progress(boss, move);
    aim.cut = g.hitIndex;
    aim.swinging = g.hit;
    aim.tIn = g.hit ? g.tIn : 0;
    aim.toWindow = g.hit ? 0 : move.segments[static_cast<size_t>(g.segment)].length - g.tIn;
    return aim;
}

// 刀は順に進むので、向きを止めたのは lockedThrough 刀目まで。
bool Locked(const BossSpinComboState& state, int cut) { return cut >= 0 && cut <= state.lockedThrough; }

// 刀の向きの記録：向き（yaw）からプレイヤーまでの角度・見えている体の向きからプレイヤーまでの角度・ねじり（度）。
void LogCut(const BossFrame& frame, const char* event, int cut) {
    const Boss& boss = frame.boss;
    const Vec3 offset = Sub(PlayerGround(frame), boss.ground);
    const bool seen = frame.player != nullptr && FlatLength(offset) > 1e-4f;
    const float toPlayer = YawOf(offset);
    const float yawError = seen ? WrapPi(toPlayer - boss.yaw) : 0.0f;
    const float bodyError = seen ? WrapPi(toPlayer - BossPose::BodyYaw(boss)) : 0.0f;
    LogExtra<224>(boss, event, "cut=%d yawError=%.1f bodyToPlayer=%.1f twist=%.1f twistTarget=%.1f distance=%.2f",
                  cut + 1, static_cast<double>(yawError / kRadiansPerDegree),
                  static_cast<double>(bodyError / kRadiansPerDegree),
                  static_cast<double>(boss.aimTwist / kRadiansPerDegree),
                  static_cast<double>(boss.aimTwistTarget / kRadiansPerDegree),
                  static_cast<double>(seen ? FlatLength(offset) : -1.0f));
}

// 向きを止める：この刀の当たりの窓が終わるまで、向き直りも斬撃の高さの狙いも動かさない。
void Lock(BossFrame& frame, int cut) {
    Boss& boss = frame.boss;
    BossSpinComboState& state = boss.spinCombo;
    state.lockedThrough = cut;
    if (static_cast<size_t>(cut) < state.lockTick.size())
        state.lockTick[static_cast<size_t>(cut)] = boss.tick;
    boss.aimFrozen = true;
    boss.aimPoint = frame.player != nullptr ? frame.playerCenter : Add(boss.ground, Forward(boss.yaw));
    LogCut(frame, "SpinLock", cut);
}

// 刺した：刀先の真下（床の高さ）を刺した所にして、引爆の予定を作る。
void Plant(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    BossSpinComboState& state = boss.spinCombo;
    state.planted = true;
    const BossSwordPoints sword = BossPose::SwordPoints(boss, BossPose::Target(boss));
    state.plantPoint = {sword.outer.x, boss.ground.y, sword.outer.z};
    state.plantTick = boss.tick;
    ++state.plantCount;
    LogExtra<192>(boss, "SpinPlant", "at=(%.3f,%.3f) reach=%.2f frame=%d count=%u",
                  static_cast<double>(state.plantPoint.x), static_cast<double>(state.plantPoint.z),
                  static_cast<double>(FlatLength(Sub(state.plantPoint, boss.ground))), state.plantFrame,
                  state.plantCount);
    GameSound::PlayAt(Se::BossMetalImpact, {state.plantPoint.x, state.plantPoint.y, state.plantPoint.z});
    BossDetonation::Schedule(frame, boss.move, std::max(0, move.hitCount - 1), state.plantPoint);
}

} // namespace

void BossSpinCombo::Begin(Boss& boss, const BossMove& move) {
    BossSpinComboState& state = boss.spinCombo;
    // 刺した所・回数は、技をまたいで見た目が読むので残す。
    const HIKARI::GameProjectFloat3 plantPoint = state.plantPoint;
    const uint64_t plantTick = state.plantTick;
    const uint32_t plantCount = state.plantCount;
    state = {};
    state.plantPoint = plantPoint;
    state.plantTick = plantTick;
    state.plantCount = plantCount;
    if (move.type != BossMoveType::SpinCombo || move.hitCount <= 0)
        return;
    state.active = true;
    state.cut = 0;
    state.turnTick[0] = boss.tick;
    // 最後の当たりの窓の終わり（技を始めてからの F）。
    int at = move.pre, lastEnd = move.pre;
    for (const BossSegment& segment : move.segments) {
        at += segment.length;
        if (segment.hit)
            lastEnd = at;
    }
    const int lastLength = move.segments.empty() ? 1 : std::max(1, move.segments.back().length);
    state.plantFrame = lastEnd - std::clamp(boss.spinPlantLeadFrames, 0, lastLength - 1);
}

void BossSpinCombo::Stop(Boss& boss) {
    BossSpinComboState& state = boss.spinCombo;
    state.active = false;
    state.lockedThrough = -1;
    state.rate = 1.0f;
    state.clock = 0.0f;
}

int BossSpinCombo::Advance(Boss& boss, const BossMove& move) {
    BossSpinComboState& state = boss.spinCombo;
    if (!state.active || move.type != BossMoveType::SpinCombo)
        return 1;
    // この tick の速さと、速さが変わる区切りまでの F（区切りを越えて進めると、元の速さで流す所を跳ばしてしまう）。
    float rate = 1.0f;
    int room = 0;
    if (boss.phase == BossActPhase::Pre) {
        const int snap = std::max(0, boss.spinWindupSnapFrames);
        const int remaining = RemainingPreFrames(boss, move);
        if (remaining > snap) {
            rate = boss.spinWindupRate;
            room = remaining - snap;
        }
    } else if (boss.phase == BossActPhase::Act) {
        const BossSegmentProgress g = BossPose::Progress(boss, move);
        if (!g.hit && g.segment >= 0 && static_cast<size_t>(g.segment) < move.segments.size()) {
            const BossSegment& gap = move.segments[static_cast<size_t>(g.segment)];
            if (gap.length >= std::max(1, boss.spinLongGapFrames)) {
                rate = boss.spinLongGapRate;
                room = gap.length - g.tIn;
            }
        }
    }
    state.rate = std::clamp(rate, 0.05f, 8.0f);
    if (room <= 0) {
        // 元の速さの所：端数を持ち越さない（区切りの前の端数で 1 F 余分に進まない）。
        state.rate = 1.0f;
        state.clock = 0.0f;
        return 1;
    }
    state.clock += state.rate;
    int step = static_cast<int>(std::floor(state.clock));
    if (step >= room) {
        step = room;
        state.clock = 0.0f;
    } else {
        state.clock -= static_cast<float>(step);
    }
    return step;
}

float BossSpinCombo::ClockFraction(const Boss& boss) { return boss.spinCombo.active ? boss.spinCombo.clock : 0.0f; }

float BossSpinCombo::ClockRate(const Boss& boss) { return boss.spinCombo.active ? boss.spinCombo.rate : 1.0f; }

void BossSpinCombo::Step(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    BossSpinComboState& state = boss.spinCombo;
    if (!state.active || move.type != BossMoveType::SpinCombo)
        return;
    const SpinAim aim = AimOf(boss, move);
    if (aim.cut != state.cut) {
        // 次の刀へ：前の刀の窓が終わった所から、また向き直る。
        state.cut = aim.cut;
        if (aim.cut >= 0 && static_cast<size_t>(aim.cut) < state.turnTick.size())
            state.turnTick[static_cast<size_t>(aim.cut)] = boss.tick;
    }
    const bool cutLeft = aim.cut < move.hitCount;
    // 表の「追尾を止める F」は、回転連撃の型では当たりの窓が始まる何 F 前に向きを止めるか。
    if (cutLeft && !Locked(state, aim.cut) && (aim.swinging || aim.toWindow <= std::max(0, move.trackStopFrames)))
        Lock(frame, aim.cut);
    boss.aimFrozen = cutLeft && Locked(state, aim.cut);
    if (aim.swinging && aim.tIn == 1)
        LogCut(frame, "SpinCut", aim.cut);
    if (!state.planted && boss.phase != BossActPhase::Pre && BossPose::MoveFrame(boss, move) >= state.plantFrame)
        Plant(frame, move);
}

void BossSpinCombo::Settle(Boss& boss, const BossMove& move) {
    if (!boss.spinCombo.active || move.type != BossMoveType::SpinCombo)
        return;
    boss.yaw = WrapPi(boss.yaw + boss.aimTwist);
    boss.aimTwist = 0.0f;
    boss.aimTwistTarget = 0.0f;
    boss.aimTwistStrike = -1;
    boss.aimTwistHeld = false;
}

} // namespace Project_TD2_2
