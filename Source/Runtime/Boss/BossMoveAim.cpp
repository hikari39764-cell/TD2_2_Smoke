#include <algorithm>
#include <cmath>

#include "BossMoveExecutor.h"
#include "BossMath.h"
#include "BossMoveExecutorInternal.h"
#include "BossPose.h"

namespace Project_TD2_2 {
namespace {
using namespace BossMath;
using namespace BossMoveExecutorDetail;

// いまの tick から、次の一撃を放つ tick まで何 tick あるか（放つ tick は 0）。もう放たない時は -1。
// 剣を振る型は振り抜いた tick（SwingStep の Release）、ほかの型は打つ区間に入った tick（ナイフ・輪）に放つ。
int FramesToRelease(const Boss& boss, const BossMove& move) {
    const bool swingType = BossMoveTable::IsSwingType(move.type);
    int accumulated = 0;
    int base = 0, now = boss.stateFrame;
    if (boss.phase == BossActPhase::Pre) {
        // 攻撃中の 0 F 目は前隙が終わる tick。残りの前隙と、まだ止まる溜めの分だけ先になる。
        base = RemainingPreFrames(boss, move);
        now = 0;
    } else if (boss.phase != BossActPhase::Act) {
        return -1;
    }
    for (size_t k = 0; k < move.segments.size(); ++k) {
        const BossSegment& segment = move.segments[k];
        const int length =
            BossMoveTable::IsMoveType(move.type) && k == 0 ? std::max(1, boss.actFrames) : segment.length;
        if (segment.hit) {
            const int release = accumulated + (swingType ? BossPose::SwingLength(boss, length) : 1);
            if (release >= now)
                return base + release - now;
        }
        accumulated += length;
    }
    return -1;
}

// 狙いのずれで、いま狙う斬り。
struct AimPlan {
    // 次に放つ（または振っている）斬り。-1 はねじらない（技の外・剣を振らない技・当たりの区間がまだ遠い・最後の当たりの
    // 後）。
    int strike = -1;
    // その斬りの角度を動かさない間か（振っている間と、向きを止めている間＝避けるための見せ場）。strike が -1 なら偽。
    bool hold = false;
};

AimPlan PlanAim(const Boss& boss) {
    if (boss.state != BossState::Act || boss.phase == BossActPhase::Post || boss.move < 0 ||
        static_cast<size_t>(boss.move) >= boss.table.GetMoves().size())
        return {};
    const BossMove& move = CurrentMove(boss);
    // 貫通の型は駆けながら振るので、止まって測った狙いのずれの表は当たらない（体は駆ける向きへ BossPierce が回す）。
    if (!BossMoveTable::IsSwingType(move.type) || move.type == BossMoveType::Pierce || move.segments.empty())
        return {};
    // 次の当たりの区間（クリップの技は当たりの窓）が始まるまでの F。放つ F（FramesToRelease）では数えない：クリップの
    // 技は窓の終わりに放つので、そこから数えると窓の始めにねじり終わらない。
    AimPlan plan;
    int toHit = 0;
    bool swinging = false;
    if (boss.phase == BossActPhase::Pre) {
        plan.strike = 0;
        toHit = RemainingPreFrames(boss, move);
    } else {
        // 当たりの区間ならその斬り、間の区間なら次の斬り（Progress の hitIndex は通り過ぎた当たりの数）。
        const BossSegmentProgress g = BossPose::Progress(boss, move);
        if (g.hitIndex >= static_cast<int>(move.strikes.size()))
            return {};
        plan.strike = g.hitIndex;
        swinging = g.hit;
        toHit = swinging ? 0 : move.segments[static_cast<size_t>(g.segment)].length - g.tIn;
    }
    // 回転連撃の型は、刀ごとに背を向けるほどねじるので、早めにねじり始める。
    const int lead = move.type == BossMoveType::SpinCombo ? boss.spinAimTwistLeadFrames : boss.aimTwistLeadFrames;
    if (toHit > lead)
        return {};
    plan.hold = swinging || boss.aimFrozen;
    return plan;
}

// 表から引いた、斬り strike をプレイヤーが distance m にいる時に当てるねじり（rad）。
// 表の角度 θ（正がボスの右）は、刀が一番当たる「ボスから見た向き」。体の向きを yaw + θ にすると、
// ボスから見たプレイヤーの向きがちょうど θ になる（右は −X、yaw は +X へ増えるので、右に落ちる斬りは体を左へ
// 回すことになる）。上限を超える角度はねじらない。
float AimTarget(const Boss& boss, int strike, float distance) {
    const BossMove& move = CurrentMove(boss);
    const float degrees = BossMoveTable::AimDegrees(BossMoveTable::Strike(move, strike), distance);
    // 回転連撃はクリップの中で回るので、刀の落ちる向きが横や背中でも、ねじって正面のプレイヤーへ合わせる。
    const float limit = move.type == BossMoveType::SpinCombo ? boss.spinAimTwistMax : boss.aimTwistMax;
    return std::abs(degrees) <= limit ? degrees * kRadiansPerDegree : 0.0f;
}

// 狙いのずれの記録（調整と確かめ用。verify.py aimcheck が読む）。
void LogAim(const Boss& boss, const char* event, int strike, float target, float distance) {
    LogExtra<128>(boss, event, "strike=%d used=%.1f distance=%.2f", strike,
                  static_cast<double>(target / kRadiansPerDegree), static_cast<double>(distance));
}

} // namespace
void BossMoveExecutor::StepAimTwist(BossFrame& frame) {
    Boss& boss = frame.boss;
    const AimPlan plan = PlanAim(boss);
    const float distance = FlatLength(Sub(PlayerGround(frame), boss.ground));
    const bool sameStrike = plan.strike == boss.aimTwistStrike;
    // 狙う斬りが無い・プレイヤーがいない間は 0 へ戻す。狙う斬りがあれば、止めている間はその角度のまま、それ以外は距離で
    // 引き直す。
    float target = 0.0f;
    if (plan.strike >= 0 && frame.player != nullptr) {
        target = plan.hold && sameStrike ? boss.aimTwistTarget : AimTarget(boss, plan.strike, distance);
        if (!sameStrike)
            LogAim(boss, "AimTwist", plan.strike, target, distance);
    }
    // 角度を止めた時（振り始め・向きを止めた時）：その斬りを振った距離と角度。
    if (plan.hold && !boss.aimTwistHeld)
        LogAim(boss, "AimHold", plan.strike, target, distance);
    boss.aimTwistHeld = plan.hold;
    boss.aimTwistStrike = plan.strike;
    boss.aimTwistTarget = target;
    const float limit = boss.aimTwistTurnRate * kRadiansPerDegree * frame.dt;
    boss.aimTwist += std::clamp(target - boss.aimTwist, -limit, limit);
}

void BossMoveExecutorDetail::UpdateAimFreeze(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    // 貫通の型の「追尾を止める F」は、放つ F からではなく技を始めてからの F。止めるのは BossPierce が向きを決める時。
    // 回転連撃の型は、当たりの窓が始まる F から数える。止めるのは BossSpinCombo。
    // 炎爆の型は、火の玉を投げる F から数える。止めるのは BossFireOrb。
    if (move.type == BossMoveType::Pierce || move.type == BossMoveType::SpinCombo || move.type == BossMoveType::FireOrb)
        return;
    const int remaining = move.trackStopFrames > 0 ? FramesToRelease(boss, move) : -1;
    const bool freeze = remaining >= 0 && remaining < move.trackStopFrames;
    if (freeze == boss.aimFrozen)
        return;
    boss.aimFrozen = freeze;
    if (!freeze)
        return;
    boss.aimPoint = frame.player != nullptr ? frame.playerCenter : Add(boss.ground, Forward(boss.yaw));
    LogExtra<160>(boss, "AimFreeze", "release=%d yaw=%.4f aim=(%.3f,%.3f,%.3f)", remaining,
                  static_cast<double>(boss.yaw), static_cast<double>(boss.aimPoint.x),
                  static_cast<double>(boss.aimPoint.y), static_cast<double>(boss.aimPoint.z));
}

} // namespace Project_TD2_2
