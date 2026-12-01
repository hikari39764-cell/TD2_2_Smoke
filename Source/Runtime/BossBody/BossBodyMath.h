#pragma once

#include <algorithm>
#include <cmath>

#include "BossBodyRig.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossPose.h"
#include "../Boss/BossRules.h"

// 体に付く効果（刀光・兜・手・胴）の置き場所の計算で共通に使う小さな道具。見た目だけが使い、規則は使わない。
namespace Project_TD2_2::BossBodyMath {

using namespace BossMath;

// 割る数・時間の下限（0 で割らない）。
inline constexpr float kTiny = 1e-4f;

inline Vec3 ClampLength(Vec3 v, float maximum) {
    const float length = Length(v);
    return length > maximum && length > kTiny ? Mul(v, maximum / length) : v;
}

using VectorMath::ExpFollow;

// value を target へ、step だけ一定の速さで寄せる（行き過ぎない）。
inline float MoveToward(float value, float target, float step) {
    return value < target ? std::min(target, value + step) : std::max(target, value - step);
}

// dt 秒の間に、span 秒で 0〜1 を渡る一定の速さが進む量（span が 0 以下なら一度に全部）。MoveToward の step に使う。
inline float StepOver(float dt, float span) { return span > 0.0f ? std::max(0.0f, dt) / span : 1.0f; }

// 表示する間は重みを上げ、表示し終わったら 0 まで戻す。
inline float BlendWeight(float weight, bool wanted, float dt, float span) {
    const float step = StepOver(dt, span);
    return wanted ? std::min(1.0f, weight + step) : std::max(0.0f, weight - step);
}

// 色の最大の成分を 1 にそろえた色合い（明るさは別に掛ける時に使う）。
inline Vec3 TintOf(Vec3 color) { return Mul(color, 1.0f / std::max({color.x, color.y, color.z, kTiny})); }

// axis に直交する向き。直交する成分が無ければ、axis に直交する何かの向きを返す。
inline Vec3 Perpendicular(Vec3 v, Vec3 axis) {
    const Vec3 fallback = std::abs(axis.y) < 0.9f ? Vec3{0.0f, -1.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
    return Normalize(ProjectOut(v, axis), Normalize(ProjectOut(fallback, axis)));
}

// いま出している技（技の最中でなければ nullptr）。
inline const BossMove* CurrentMove(const Boss& boss) {
    return BossRules::GetMove(boss, BossRules::GetCurrentMove(boss));
}

// フェーズ 2 の見た目（燃える胴・灼けた鎧・場の色・待機の構え・火の目）を出すか。見た目の切り替えの入口はここ 1 か所。
// 変わり目の演出をする時は、その閃光（爆の、刀が地面を離れた tick。飛ばした時はその tick）で切り替わる。
// 演出を切った時は、規則がフェーズ 2 に入った tick から。刀の火は規則の IsBladeLit が決めるので別（演出の間の刀身は
// BossPhaseShiftVisuals が決める）。
inline bool PhaseTwoLook(const Boss& boss) { return boss.lastPhaseNumber >= 2 && !boss.phaseTwoLookPending; }

// 見える刀の、剣の付け根から剣先までの長さ。当たりの線（剣の長さ＋剣先の霞）より先へは伸ばさない。
inline float VisibleSwordLength(const Boss& boss, const BossBody& body) {
    const float authored = body.bodySwordVisibleLength > 0.0f ? body.bodySwordVisibleLength : boss.swordLength;
    return std::min(authored, boss.swordLength + boss.swordHazeLength);
}

// 見える刀の、握りの中央から剣先までの長さ。
inline float VisibleBladeReach(const Boss& boss, const BossBody& body) {
    return std::max(0.01f, VisibleSwordLength(boss, body) - body.bodySwordGripAlong);
}

// 刀の模型の拡大（見える刀の長さに合わせる）と、手の模型の拡大。
inline float SwordScale(const Boss& boss, const BossBody& body) {
    return VisibleBladeReach(boss, body) / std::max(0.01f, body.bodySwordModelLength);
}
inline float HandScale(const Boss& boss, const BossBody& body) { return SwordScale(boss, body) * body.bodyHandScale; }

} // namespace Project_TD2_2::BossBodyMath
