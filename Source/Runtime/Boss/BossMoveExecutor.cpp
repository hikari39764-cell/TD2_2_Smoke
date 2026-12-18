#include "BossMoveExecutor.h"
#include "../Common/GameSound.h"

#include <algorithm>
#include <cmath>

#include "BossBurnMarks.h"
#include "BossFireOrb.h"
#include "BossKasumiStep.h"
#include "BossMath.h"
#include "BossMoveExecutorInternal.h"
#include "../BossBody/BossAnimBody.h"
#include "BossPierce.h"
#include "BossPose.h"
#include "BossSelection.h"
#include "BossSpecialMoves.h"
#include "BossSpinCombo.h"
#include "BossWaves.h"
#include "../Common/FieldValues.h"

namespace Project_TD2_2 {
namespace {

// 剣の当たりを、前の tick の剣からいまの剣までの間で何か所に分けて確かめるか（速い振りが体を飛び越えないように）。
constexpr int kSwordSweepSteps = 4;

using namespace BossMath;
using namespace BossMoveExecutorDetail;

// 体の動きをなめらかにする追従の割合（1 tick あたり）。
constexpr float kVelocityBlend = 0.04f;
constexpr float kIdleHeightBlend = 0.3f;
constexpr float kFloatAttackBlend = 0.1f;
constexpr float kFloatMoveBlend = 0.035f;
constexpr float kFloatIdleBlend = 0.02f;
// 待機中の横歩き：24F を過ぎたら 30F ごとに 30% で向きを変える。
constexpr int kStrafeFlipStart = 24;
constexpr int kStrafeFlipEvery = 30;
constexpr float kStrafeFlipChance = 0.3f;
// 浮く高さを選び直す間隔 (F)：50〜130。
constexpr int kFloatRetargetMin = 50;
constexpr int kFloatRetargetSpread = 80;
// 上段：前隙の最後の 15% で踏み込む。
constexpr float kOverheadLungeStart = 0.85f;
// Smooth（3 次の曲線）で動く時の、中ほどの最大の速さが平均の何倍か。
constexpr float kSmoothPeak = 1.5f;

// 構え：剣が止まって霞が剣先に集まる → kamaeFrames F 後に振る。
void Glint(Boss& boss) {
    boss.glintFrames = std::max(1, boss.kamaeSmokeFrames);
    Log(boss, "Kamae");
}

Vec3 AimDirection(const BossFrame& frame, Vec3 from) {
    const Vec3 forward = Forward(frame.boss.yaw);
    if (frame.player == nullptr)
        return forward;
    // 追尾を止めている間は、止めた時のプレイヤーの位置へ放つ（高さの狙いも動かさない）。
    const Vec3 target = frame.boss.aimFrozen ? frame.boss.aimPoint : frame.playerCenter;
    const float horizontal = std::max(1.0f, FlatLength(Sub(target, from)));
    const Vec3 aim{forward.x * horizontal, target.y + frame.boss.playerAimHeight - from.y, forward.z * horizontal};
    return Normalize(aim, forward);
}

// 溜めの揺らぎで構えたまま止まっている tick（前隙の windupHoldAt F 目で、まだ止まる F が残っている）。
bool Holding(const Boss& boss) {
    return boss.phase == BossActPhase::Pre && boss.windupHold > 0 && boss.stateFrame == boss.windupHoldAt;
}

// 連撃の左右移動：一撃ごとに左右交互へ動く。構えに入るところが一番速く、振る瞬間に向けて減速する。
void SideMove(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    if (move.type != BossMoveType::String || !(move.side > 0.0f) || move.segments.empty())
        return;
    int firstHit = 0;
    while (firstHit < static_cast<int>(move.segments.size()) && !move.segments[static_cast<size_t>(firstHit)].hit)
        ++firstHit;
    if (firstHit >= static_cast<int>(move.segments.size()))
        return;
    int strike = 0, tw = 0, length = 1;
    if (boss.phase == BossActPhase::Pre) {
        tw = boss.stateFrame;
        length = move.pre + BossPose::SwingLength(boss, move.segments[static_cast<size_t>(firstHit)].length);
    } else if (boss.phase == BossActPhase::Act) {
        const auto g = BossPose::Progress(boss, move);
        const BossSegment& segment = move.segments[static_cast<size_t>(g.segment)];
        strike = segment.strike;
        if (g.hit) {
            const int before =
                g.segment == firstHit ? move.pre : move.segments[static_cast<size_t>(g.segment - 1)].length;
            tw = before + g.tIn;
            length = before + g.swingLength;
        } else {
            if (static_cast<size_t>(g.segment + 1) >= move.segments.size())
                return;
            tw = g.tIn;
            length =
                segment.length + BossPose::SwingLength(boss, move.segments[static_cast<size_t>(g.segment + 1)].length);
        }
    } else {
        return;
    }
    if (tw < 1 || tw > length)
        return;
    const auto ease = [](float u) { return 1.0f - std::pow(1.0f - std::clamp(u, 0.0f, 1.0f), 3.0f); };
    const float d = move.side * (ease(static_cast<float>(tw) / length) - ease(static_cast<float>(tw - 1) / length));
    const Vec3 toPlayer = FlatNormalize(Sub(PlayerGround(frame), boss.ground));
    const BossStrikeDirection direction = BossMoveTable::Strike(move, strike).direction;
    // 横の一撃は左へ、縦の一撃は右へ（プレイヤーから見た左右）。袈裟などは左右交互。矢印の ←→ は横、↑ は縦と同じ。
    const bool across = direction == BossStrikeDirection::Horizontal || direction == BossStrikeDirection::Left ||
                        direction == BossStrikeDirection::Right;
    const bool upright = direction == BossStrikeDirection::Vertical || direction == BossStrikeDirection::Up;
    const float sign = across ? -1.0f : upright ? 1.0f : (strike % 2 ? -1.0f : 1.0f) * boss.sideSign;
    boss.ground = Add(boss.ground, Mul(VectorMath::FlatLeft(toPlayer), d * sign));
}

// 長さ length m を滑る長さ (F)。最短は base で、最大の速さ（Smooth は中ほどで平均の 1.5 倍）が slideMaxSpeed を
// 超えないように延ばす。前隙より長くはしない。
int SlideFrames(const Boss& boss, const BossMove& move, float length, int base, float dt) {
    const int longest = std::max(1, move.pre - 1);
    int frames = base;
    // 溜めの揺らぎで止まる技は、止まり終えてから滑る（滑る途中で止まらない）。
    if (boss.slideMaxSpeed > 0.0f && boss.windupHold == 0)
        frames = std::max(frames, static_cast<int>(std::ceil(kSmoothPeak * length / (boss.slideMaxSpeed * dt))));
    return std::clamp(frames, 1, longest);
}

// 滑り出す tick に行き先を決める。プレイヤーより手前に止まり、滑り始めと終わりで速さを 0 にする。
float Slide(BossFrame& frame, const BossMove& move, Vec3 toPlayer, float distance, bool dash) {
    Boss& boss = frame.boss;
    if (frame.player == nullptr)
        return -1.0f;
    if (!boss.dashStarted) {
        float length = std::max(0.0f, distance - (dash ? boss.dashStopDistance : boss.slideInStopDistance));
        if (!dash)
            length = std::min(length, move.slideIn);
        const int base = dash ? boss.dashSlideFrames : boss.slideInFrames;
        if (boss.stateFrame < move.pre - SlideFrames(boss, move, length, base, frame.dt))
            return -1.0f;
        const int slide = std::max(1, move.pre - boss.stateFrame);
        // 前隙を全部使っても速すぎる距離は、最大の速さで行ける所まで（プレイヤーの手前で止まる）。
        if (boss.slideMaxSpeed > 0.0f)
            length = std::min(length, boss.slideMaxSpeed * frame.dt * static_cast<float>(slide) / kSmoothPeak);
        boss.dashStarted = true;
        boss.slideStart = boss.stateFrame;
        boss.dashFrom = boss.ground;
        boss.dashTo = Add(boss.ground, Mul(toPlayer, length));
        BossMoveExecutor::ClampToArena(boss, boss.dashTo);
        if (dash) {
            GameSound::PlayAt(Se::BossDash, {boss.dashFrom.x, boss.dashFrom.y, boss.dashFrom.z});
            LogExtra<96>(boss, "DashSlide", "distance=%.3f frames=%d",
                         static_cast<double>(FlatLength(Sub(boss.dashTo, boss.dashFrom))), slide);
        } else {
            LogExtra<96>(boss, "SlideIn", "distance=%.3f frames=%d", static_cast<double>(length), slide);
        }
    }
    const float share = Share(boss.stateFrame - boss.slideStart, std::max(1, move.pre - boss.slideStart));
    boss.ground = Lerp(boss.dashFrom, boss.dashTo, Smooth(share));
    return share;
}

void DashSlide(BossFrame& frame, const BossMove& move, Vec3 toPlayer, float distance) {
    Boss& boss = frame.boss;
    const float share = Slide(frame, move, toPlayer, distance, true);
    if (share < 0.0f)
        return;
    if (share >= 1.0f && !boss.dashLanded) {
        boss.dashLanded = true;
        BossBurnMarks::DashLanded(frame, move);
    }
    if (!boss.aimFrozen)
        boss.yaw = YawOf(Sub(PlayerGround(frame), boss.ground));
}

void ComboLand(Boss& boss) {
    if (!(boss.landFrom > 0.0f))
        return;
    const float k = Share(boss.stateFrame, std::max(1, boss.comboLandFrames));
    boss.height = boss.landFrom * (1.0f - k * k);
}

void PreShift(Boss& boss, const BossMove& move, Vec3 forward) {
    const int t = boss.stateFrame;
    // 表の「前隙の移動 m」：構えに入るまで（振り上げの間）に、滑らかに前へ・後ろへ動く。
    const int span = std::max(1, move.pre - std::min(boss.kamaeFrames, move.pre - 1));
    if (t <= span) {
        const float d = move.preShift * (Smooth(Share(t, span)) - Smooth(Share(t - 1, span)));
        boss.ground = Add(boss.ground, Mul(forward, d));
        BossMoveExecutor::ClampToArena(boss, boss.ground);
    }
}

void OverheadLeap(Boss& boss, const BossMove& move, Vec3 forward, float distance, float progress) {
    const int t = boss.stateFrame;
    const int leap = std::clamp(boss.overheadLeapFrames, 0, std::max(0, move.pre - 1));
    if (leap > 0) {
        const int start = move.pre - leap;
        if (t == start + 1) {
            boss.dashFrom = boss.ground;
            const float length =
                std::clamp(distance - boss.overheadLeapStop, -boss.overheadLeapBack, boss.overheadLeapMax);
            boss.dashTo = Add(boss.ground, Mul(forward, length));
            BossMoveExecutor::ClampToArena(boss, boss.dashTo);
            LogExtra<64>(boss, "OverheadLeap", "distance=%.3f", static_cast<double>(length));
        }
        if (t > start) {
            const float k = Share(t - start, leap);
            boss.ground = Lerp(boss.dashFrom, boss.dashTo, Smooth(k));
            boss.height = boss.overheadLeapHeight * std::sin(kPi * k);
        }
    } else if (progress > kOverheadLungeStart) {
        boss.ground = Add(boss.ground, Mul(forward, boss.overheadLungeDistance /
                                                        std::max(1.0f, move.pre * (1.0f - kOverheadLungeStart))));
    }
}

void PreMotion(BossFrame& frame, const BossMove& move, float progress, Vec3 toPlayer, float distance) {
    Boss& boss = frame.boss;
    const int t = boss.stateFrame;
    // 溜めの揺らぎで止まっている間も、構えと同じく歩かない。
    const bool inKamae = move.pre - t < std::min(boss.kamaeFrames, move.pre) || Holding(boss);
    // 前隙の間はずっとプレイヤーを向く（追尾を止めている間は FaceRate が向かない）。
    const float turnRate = move.type == BossMoveType::Overhead ? boss.overheadTurnRate
                           : move.type == BossMoveType::Pierce ? BossPierce::TurnRate(boss, move)
                                                               : boss.preTurnRate;
    BossMoveExecutor::FaceRate(frame, turnRate);
    const Vec3 forward = Forward(boss.yaw);
    switch (move.type) {
    case BossMoveType::Dash: DashSlide(frame, move, toPlayer, distance); break;
    case BossMoveType::SlashR:
    case BossMoveType::SlashL:
    case BossMoveType::SlashH:
    case BossMoveType::SlashHR:
    case BossMoveType::SlashV:
        ComboLand(boss);
        if (move.sidestep)
            BossKasumiStep::Sidestep(frame, move);
        else if (move.slideIn > 0.0f)
            Slide(frame, move, toPlayer, distance, false);
        else if (move.preShift != 0.0f)
            PreShift(boss, move, forward);
        // 「滑って入る m」に 0 と書いた技は、その場で構える（溜め横など）。
        else if (!inKamae && !move.holdPre)
            boss.ground = Add(boss.ground, Mul(forward, boss.slashApproachSpeed * frame.dt));
        break;
    case BossMoveType::Overhead: OverheadLeap(boss, move, forward, distance, progress); break;
    // 回転連撃は、その場で構えて回る（歩み寄らない・滑り込まない）。
    case BossMoveType::SpinCombo: break;
    case BossMoveType::String:
        if (move.slideIn > 0.0f)
            Slide(frame, move, toPlayer, distance, false);
        else if (distance > boss.stringApproachStop && !inKamae)
            boss.ground = Add(boss.ground, Mul(forward, boss.stringApproachSpeed * frame.dt));
        break;
    default: BossSpecialMoves::Pre(frame, move, progress); break;
    }
}

// 溜め：攻撃中の、当たりの無い区間が chargeMinFrames F 以上続く所（溜め横の、軽い一刀と重い一刀の間など）。
bool IsChargeGap(const Boss& boss, const BossMove& move, int segment) {
    if (segment < 0 || static_cast<size_t>(segment) >= move.segments.size())
        return false;
    const BossSegment& gap = move.segments[static_cast<size_t>(segment)];
    return !gap.hit && gap.length >= boss.chargeMinFrames;
}

void ActMotion(BossFrame& frame, const BossMove& move, const BossSegmentProgress& g, float progress) {
    Boss& boss = frame.boss;
    if (!g.hit) {
        if (move.type == BossMoveType::String)
            BossMoveExecutor::FaceRate(frame, boss.stringGapTurnRate);
        // 回転連撃は、刀と刀の間に spinTurnRate でプレイヤーへ向き直る（0 なら向き直らず、クリップの回りだけで斬る）。
        else if (move.type == BossMoveType::SpinCombo)
            BossMoveExecutor::FaceRate(frame, boss.spinTurnRate);
        // 溜めの間は、プレイヤーの方へ向き続ける（歩くだけでは剣気の線から外れられない）。放つ直前は
        // 「追尾を止める F」で向きが止まるので、転がる時機で避けられる。
        else if (BossMoveTable::IsSwingType(move.type) && IsChargeGap(boss, move, g.segment))
            BossMoveExecutor::FaceRate(frame, boss.chargeTurnRate);
    }
    if (BossMoveTable::IsMoveType(move.type)) {
        const Vec3 offset = Sub(PlayerGround(frame), boss.ground);
        const float distance = FlatLength(offset);
        const Vec3 toPlayer = FlatNormalize(offset);
        BossMoveExecutor::FaceRate(frame, boss.idleTurnRate);
        const Vec3 side{toPlayer.z, 0.0f, -toPlayer.x};
        const Vec3 tangent = Mul(side, boss.strafe);
        const bool sideways = move.type == BossMoveType::WalkSide ||
                              (move.type == BossMoveType::WalkIn && distance < boss.walkInStopDistance);
        if (sideways || move.type == BossMoveType::WalkIn) {
            const Vec3 want =
                sideways ? Mul(tangent, boss.walkSpeed) : Mul(toPlayer, boss.walkSpeed * boss.walkInSpeedScale);
            boss.velocity = Lerp(boss.velocity, want, kVelocityBlend);
            boss.ground = Add(boss.ground, Mul(boss.velocity, frame.dt));
        } else if (move.type == BossMoveType::Backstep) {
            BossMoveExecutor::StepBack(frame, progress);
        }
    }
}

// 踏み込み：振っている間にプレイヤーへ近づく（距離は表の「踏み込み m」）。近すぎるときは止まる。
void StepIn(BossFrame& frame, const BossStrikeData& strike, const BossSegmentProgress& g) {
    Boss& boss = frame.boss;
    if (!(strike.step > 0.0f) || g.tIn > g.swingLength || g.tIn < 1)
        return;
    float d = strike.step * (Smooth(static_cast<float>(g.tIn) / g.swingLength) -
                             Smooth(static_cast<float>(g.tIn - 1) / g.swingLength));
    const float room = FlatLength(Sub(PlayerGround(frame), boss.ground)) -
                       (boss.bodyRadius + boss.playerHitRadius + boss.stepInClearance);
    d = std::min(d, std::max(0.0f, room));
    if (d > 0.0f)
        boss.ground = Add(boss.ground, Mul(Forward(boss.yaw), d));
}

// 剣を振り抜いた瞬間：剣先が描いた霞の弧から、ボスが向いている方向へまっすぐ斬撃を飛ばす（斬撃は追尾しない）。
void Release(BossFrame& frame, BossSwing& swing) {
    Boss& boss = frame.boss;
    if (swing.samples < 2 || swing.released)
        return;
    swing.released = true;
    // 当て方が「実」の技・斬撃速度が 0 の一撃は、斬撃を飛ばさない（実体の刀だけで当てる）。
    if (CurrentMove(boss).delivery == BossDelivery::Blade ||
        !(BossMoveTable::Strike(CurrentMove(boss), swing.strike).speed > 0.0f))
        return;
    const Vec3 forward = Forward(boss.yaw);
    const float minimumAhead = boss.bodyRadius + boss.waveForward;
    // 刀に合わせる：刀が正面を斬った部分の記録がある時（刀の線が面を掃いている）だけ。無ければ前の作りで放つ。
    const bool fromBlade = boss.waveFromBlade && swing.cutStarted && swing.reach > -1.0e8f &&
                           Dot(swing.cutNormal, swing.cutNormal) > 1e-6f;
    Vec3 from{};
    if (fromBlade) {
        // 剣先が前へ一番出た時の、刃の上の点。体の中からは出さない。
        from = Lerp(swing.reachBase, swing.reachOuter, std::clamp(boss.waveBladeShare, 0.0f, 1.0f));
        const Vec3 offset = Sub(from, boss.ground);
        const float ahead = offset.x * forward.x + offset.z * forward.z;
        if (ahead < minimumAhead)
            from = Add(from, Mul(forward, minimumAhead - ahead));
        from.y =
            boss.ground.y + std::clamp(from.y - boss.ground.y, boss.waveMinHeight, boss.waveMaxHeight + boss.height);
    } else {
        const float averageHeight = swing.heightSum / static_cast<float>(swing.samples);
        from = Add(boss.ground, Mul(forward, minimumAhead));
        from.y = boss.ground.y + std::clamp(averageHeight, boss.waveMinHeight, boss.waveMaxHeight + boss.height);
    }
    const Vec3 direction = AimDirection(frame, from);
    // 三日月の幅の向き：刀の線が掃いた面の中で、飛ぶ向きに直交する向き（剣先が動いた側を正にする）。
    // 合わせない時は、剣先の最初と最後を結ぶ線を、飛ぶ向きに直交させる。
    const Vec3 travel = fromBlade ? Sub(swing.reachOuter, swing.cutFirstOuter) : Sub(swing.lastOuter, swing.firstOuter);
    const Vec3 chord = Sub(swing.lastOuter, swing.firstOuter);
    Vec3 across = Sub(chord, Mul(direction, Dot(chord, direction)));
    if (fromBlade) {
        Vec3 plane = Normalize(Cross(swing.cutNormal, direction), across);
        if (Dot(plane, travel) < 0.0f)
            plane = Mul(plane, -1.0f);
        // wavePlaneMatch で、前の作りの向き（剣先の最初と最後を結ぶ線）から、刀が斬った面の向きへ寄せる。
        Vec3 loose = Normalize(across, plane);
        if (Dot(loose, plane) < 0.0f)
            loose = Mul(loose, -1.0f);
        across = Lerp(loose, plane, std::clamp(boss.wavePlaneMatch, 0.0f, 1.0f));
    }
    if (Dot(across, across) < 1e-4f)
        across = Cross(direction, {0.0f, 1.0f, 0.0f});
    BossSlashLaunch launch;
    launch.from = from;
    launch.direction = direction;
    launch.across = Normalize(across, {1.0f, 0.0f, 0.0f});
    launch.startWidth = Length(travel);
    launch.noHit = swing.done;
    launch.move = boss.move;
    launch.strike = swing.strike;
    // 溜めの後の一刀は、大きい剣気を放つ（長く溜めた分の見返り）。
    launch.sizeScale = swing.charged ? boss.chargeWaveScale : 1.0f;
    if (boss.traceEveryFrames > 0) {
        // 振った剣の弧（剣先の最初と最後）と、斬撃を放つ所のずれを確かめる記録。
        GameLog::InfoBounded<384>(
            "Boss",
            "SlashArc tick=%llu strike=%d samples=%d fromBlade=%d firstOuter=(%.3f,%.3f,%.3f) "
            "lastOuter=(%.3f,%.3f,%.3f) "
            "lastBase=(%.3f,%.3f,%.3f) from=(%.3f,%.3f,%.3f) ground=(%.3f,%.3f,%.3f) forward=(%.3f,%.3f)",
            static_cast<unsigned long long>(boss.tick), swing.strike, swing.samples, static_cast<int>(fromBlade),
            static_cast<double>(swing.firstOuter.x), static_cast<double>(swing.firstOuter.y),
            static_cast<double>(swing.firstOuter.z), static_cast<double>(swing.lastOuter.x),
            static_cast<double>(swing.lastOuter.y), static_cast<double>(swing.lastOuter.z),
            static_cast<double>(swing.lastBase.x), static_cast<double>(swing.lastBase.y),
            static_cast<double>(swing.lastBase.z), static_cast<double>(from.x), static_cast<double>(from.y),
            static_cast<double>(from.z), static_cast<double>(boss.ground.x), static_cast<double>(boss.ground.y),
            static_cast<double>(boss.ground.z), static_cast<double>(forward.x), static_cast<double>(forward.z));
    }
    swing.waveId = BossWaves::SpawnSlash(frame, launch);
    ++boss.releaseCount;
    BossBurnMarks::Released(frame, CurrentMove(boss), swing.strike);
}

// 攻撃中：剣を振り抜く間に剣先の霞が斬撃になり、振り抜いた瞬間にそのまま飛ぶ（1 振り＝1 つの斬撃）。
void SwingStep(BossFrame& frame, const BossMove& move, const BossSegmentProgress& g) {
    Boss& boss = frame.boss;
    if (g.segment < 0 || static_cast<size_t>(g.segment) >= boss.swings.size())
        return;
    BossSwing& swing = boss.swings[static_cast<size_t>(g.segment)];
    if (!swing.active) {
        swing = {};
        swing.active = true;
        swing.strike = g.hitIndex;
        swing.charged = IsChargeGap(boss, move, g.segment - 1);
        GameSound::PlayAt(Se::BossSwordSwing, {boss.ground.x, boss.ground.y, boss.ground.z});
    }
    if (boss.segmentDone[static_cast<size_t>(g.segment)])
        return;
    // tick の途中の向き：攻撃中の最後の tick は、この後で後隙・次の技へ状態が変わる。tick の終わりに求める swordPose は
    // 変わった後の向きなので、当たりには使えない。
    const BossSwordPoints sword = BossPose::SwordPoints(boss, BossPose::Target(boss));
    const bool first = swing.samples == 0;
    const Vec3 previousBase = first ? sword.base : swing.lastBase;
    const Vec3 previousOuter = first ? sword.outer : swing.lastOuter;
    if (first)
        swing.firstOuter = sword.outer;
    swing.lastOuter = sword.outer;
    swing.lastBase = sword.base;
    swing.heightSum += sword.outer.y - boss.ground.y;
    ++swing.samples;
    // 刀が正面を斬る部分：刀の線が掃いた面と、剣先がボスの前へ一番出た所を覚える。そこを過ぎた tick に斬撃を放つ。
    const Vec3 blade = Normalize(Sub(sword.outer, sword.base), Forward(boss.yaw));
    bool passedFront = false;
    if (static_cast<float>(g.tIn) >= static_cast<float>(g.swingLength) * boss.waveCutShare) {
        if (!swing.cutStarted) {
            swing.cutStarted = true;
            swing.cutFirstOuter = previousOuter;
        }
        if (!first)
            swing.cutNormal = Add(swing.cutNormal, Cross(swing.lastBlade, blade));
        const Vec3 ahead = Forward(boss.yaw);
        const Vec3 tip = Sub(sword.outer, boss.ground);
        const float reach = tip.x * ahead.x + tip.z * ahead.z;
        if (reach > swing.reach) {
            swing.reach = reach;
            swing.reachBase = sword.base;
            swing.reachOuter = sword.outer;
        } else {
            passedFront = true;
        }
    }
    swing.lastBlade = blade;
    // 剣が描く霞（場の霧へ入れる。描画フレームで注入する）。
    boss.fx.swordSmoke = true;
    boss.fx.swordInner = sword.inner;
    boss.fx.swordOuter = sword.outer;
    boss.fx.swordSmokeRate = boss.swingSmoke / static_cast<float>(std::max(1, g.swingLength)) / frame.dt;
    // 振っている剣そのものの当たり：剣が描いている霞の弧と同じ一撃（当たる・抜けるは 1 回だけ）。速い振りは 1 tick に
    // 40 度ほど回り、プレイヤーの体を tick の間で飛び越えるので、前の tick の剣からいまの剣までを分けて確かめる。
    // 当て方が「霞」の技は、刀そのものでは当てない（飛ぶ斬撃だけ）。
    bool touched = false;
    for (int k = 1; k <= kSwordSweepSteps && !swing.done && !touched && move.delivery != BossDelivery::Haze; ++k) {
        const float u = static_cast<float>(k) / static_cast<float>(kSwordSweepSteps);
        touched = BossWaves::Touches(frame, Lerp(previousBase, sword.base, u), Lerp(previousOuter, sword.outer, u),
                                     boss.thickness);
    }
    if (!swing.done && touched) {
        const BossStrikeData& strike = BossMoveTable::Strike(move, g.hitIndex);
        BossWaves::HitPlayer(frame, strike.damage, Sub(PlayerGround(frame), boss.ground), strike.blow, boss.move,
                             g.hitIndex, "sword", boss.bladeLit);
        swing.done = true;
        // 同じ一撃の斬撃をもう放っていたら、そちらは当たらなくする。
        BossWaves::SpendWave(boss, swing.waveId);
    }
    // 刀に合わせて放つ：剣先が前へ一番出た所を過ぎた tick。振り抜くまでに放っていなければ、振り抜いた tick に放つ。
    if (boss.waveFromBlade && passedFront)
        Release(frame, swing);
    if (g.tIn >= g.swingLength) {
        boss.segmentDone[static_cast<size_t>(g.segment)] = true;
        Release(frame, swing);
    }
}

} // namespace

void BossMoveExecutor::StepBack(BossFrame& frame, float progress) {
    Boss& boss = frame.boss;
    const Vec3 toPlayer = FlatNormalize(Sub(PlayerGround(frame), boss.ground));
    const float u = std::clamp(progress, 0.0f, 1.0f);
    // 重さ：始めは動かずに蹴り、空中は速さが始めと終わりで 0 の曲線（1 tick の進みが途切れない）、
    // 終わりは着地して止まる。
    const float takeoff = std::clamp(boss.backstepTakeoffShare, 0.0f, 0.5f);
    const float land = std::clamp(boss.backstepLandShare, 0.0f, 0.5f);
    const float air = std::max(0.05f, 1.0f - takeoff - land);
    const float v = std::clamp((u - takeoff) / air, 0.0f, 1.0f);
    // 速さが peak で最も大きい 0〜1 の進み（BossPose の振りの曲線と同じ作り：曲げてから両端で速さ 0 の 5 次の曲線へ）。
    const float bend = std::log(0.5f) / std::log(std::clamp(boss.backstepPeakShare, 0.1f, 0.9f));
    const float x = std::pow(v, bend);
    const float along = Smootherstep(x);
    boss.ground = Add(boss.stepFrom, Mul(toPlayer, -boss.backstepDistance * along));
    boss.height = boss.backstepHeight * std::sin(v * kPi);
}

void BossMoveExecutor::ClampToArena(const Boss& boss, Vec3& point) {
    const Vec3 offset = Sub(point, ToGP(boss.arenaCenter));
    const float distance = FlatLength(offset);
    if (distance > boss.arenaRadius && distance > 0.0f) {
        point.x = boss.arenaCenter.x + offset.x * boss.arenaRadius / distance;
        point.z = boss.arenaCenter.z + offset.z * boss.arenaRadius / distance;
    }
}

bool BossMoveExecutor::IsWalking(const Boss& boss) {
    if (boss.state != BossState::Act || boss.phase != BossActPhase::Act || boss.move < 0 ||
        static_cast<size_t>(boss.move) >= boss.table.GetMoves().size())
        return false;
    const BossMoveType type = CurrentMove(boss).type;
    return type == BossMoveType::WalkSide || type == BossMoveType::WalkIn;
}

void BossMoveExecutor::FaceRate(BossFrame& frame, float degreesPerSecond) {
    Boss& boss = frame.boss;
    // 追尾を止めている間は向き直らない（どの型の、前隙・攻撃中のどの向き直りも）。
    if (frame.player == nullptr || boss.aimFrozen)
        return;
    const Vec3 offset = Sub(PlayerGround(frame), boss.ground);
    if (FlatLength(offset) < 1e-4f)
        return;
    const float delta = WrapPi(YawOf(offset) - boss.yaw);
    const float limit = degreesPerSecond * kRadiansPerDegree * frame.dt;
    boss.yaw = WrapPi(boss.yaw + std::clamp(delta, -limit, limit));
}

void BossMoveExecutor::StepFloat(Boss& boss) {
    if (--boss.floatTimer <= 0) {
        boss.floatTarget = Lerp(boss.floatMin, std::max(boss.floatMin, boss.floatMax), BossRandom(boss));
        boss.floatTimer = kFloatRetargetMin + static_cast<int>(BossRandom(boss) * kFloatRetargetSpread);
    }
    const bool walking =
        boss.state == BossState::Act && boss.move >= 0 && BossMoveTable::IsMoveType(CurrentMove(boss).type);
    const bool moving = boss.state == BossState::Idle || walking;
    // 攻撃するときは低く降りて、剣がプレイヤーの高さを通るようにする。
    const bool attacking = (boss.state == BossState::Act && !walking && boss.phase != BossActPhase::Post) ||
                           boss.state == BossState::Stunned;
    const float target =
        attacking ? boss.floatMin : std::clamp(boss.floatTarget, boss.floatMin, std::max(boss.floatMin, boss.floatMax));
    boss.floatHeight += (target - boss.floatHeight) * (attacking ? kFloatAttackBlend
                                                       : moving  ? kFloatMoveBlend
                                                                 : kFloatIdleBlend);
    boss.floatHeight = std::clamp(boss.floatHeight, boss.floatMin, std::max(boss.floatMin, boss.floatMax));
}

void BossMoveExecutor::Start(BossFrame& frame, int moveIndex, int chain) {
    Boss& boss = frame.boss;
    // 前の技が貫通の型なら、回していた体の向きを向きへ移してから始める（下で回しを 0 に戻す）。
    BossPierce::Stop(boss);
    const BossMove& move = boss.table.GetMoves()[static_cast<size_t>(moveIndex)];
    if (!BossMoveTable::IsMoveType(move.type))
        boss.velocity = {};
    for (auto& swing : boss.swings)
        swing = {};
    boss.state = BossState::Act;
    boss.phase = BossActPhase::Pre;
    boss.move = moveIndex;
    boss.stateFrame = 0;
    boss.chain = chain;
    boss.segmentDone.assign(move.segments.size(), false);
    boss.dashStarted = false;
    boss.dashLanded = false;
    boss.glintFrames = 0;
    boss.spin = 0.0f;
    boss.spinRingOut = false;
    boss.spinRingHit = -1;
    boss.landFrom = boss.height;
    boss.sideSign = BossRandom(boss) < 0.5f ? 1.0f : -1.0f;
    boss.actFrames = move.act;
    if (BossMoveTable::IsMoveType(move.type) && !move.segments.empty()) {
        // 移動の長さは出すたびにランダム。
        const BossSegment& segment = move.segments[0];
        boss.actFrames =
            std::max(1, static_cast<int>(std::floor(Lerp(static_cast<float>(segment.rangeMin),
                                                         static_cast<float>(segment.rangeMax), BossRandom(boss)) +
                                                    0.5f)));
        boss.strafe = BossRandom(boss) < 0.5f ? 1.0f : -1.0f;
    }
    // 後ろへ跳ぶ型（後ろへ下がる）の跳び始め。
    boss.stepFrom = boss.ground;
    boss.aimFrozen = false;
    boss.windupHits = 0;
    boss.windupHold = 0;
    boss.switchRolled = false;
    // 構えきる F（構えの合図の F）。前隙が短すぎて止まれない技は揺らがない。突進横なぎは滑り出す前（滑る途中で
    // 止まらない）。
    boss.windupHoldAt = move.pre - std::min(boss.kamaeFrames, move.pre - 1);
    if (move.type == BossMoveType::Dash)
        boss.windupHoldAt = std::max(1, move.pre - std::clamp(boss.dashSlideFrames, 1, std::max(1, move.pre - 1)) - 1);
    // 上段溜めは跳び込む前に溜めを揺らがせる（跳ぶ途中で止まらない）。
    if (move.type == BossMoveType::Overhead && boss.overheadLeapFrames > 0)
        boss.windupHoldAt =
            std::max(1, move.pre - std::clamp(boss.overheadLeapFrames, 1, std::max(1, move.pre - 1)) - 1);
    const std::vector<int>& extras =
        boss.lastPhaseNumber >= 2 && !move.windupExtrasPhase2.empty() ? move.windupExtrasPhase2 : move.windupExtras;
    if (!extras.empty() && move.pre >= 2) {
        // 最初の溜めが毎回同じ長さにならないよう、技を始めた tick を乱数に混ぜる。
        boss.random ^= static_cast<uint32_t>(boss.tick) * kBossRandomSeedMix;
        const size_t count = extras.size();
        const size_t pick = std::min(count - 1, static_cast<size_t>(BossRandom(boss) * static_cast<float>(count)));
        boss.windupHold = std::max(0, extras[pick]);
        GameLog::InfoBounded<192>("Boss", "Windup tick=%llu move=%s extra=%d pick=%zu/%zu",
                                  static_cast<unsigned long long>(boss.tick), move.name.c_str(), boss.windupHold,
                                  pick + 1, count);
    }
    LogExtra<192>(boss, "MoveStart", "type=%s pre=%d extra=%d act=%d post=%d hits=%d",
                  BossMoveTable::TypeKey(move.type), move.pre, boss.windupHold, boss.actFrames, move.post,
                  move.hitCount);
    BossBurnMarks::LightBlade(boss, move);
    BossKasumiStep::Begin(frame, move);
    BossPierce::Begin(boss, move);
    BossSpinCombo::Begin(boss, move);
    BossFireOrb::Begin(boss, move);
}

namespace {
using StepResult = BossMoveExecutor::StepResult;

bool TryWindupSwitch(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    // 構えきった時だけ変化を試す。いまの構えから、変化先の短い前隙へつなぐ。
    if (boss.phase != BossActPhase::Pre || boss.switchRolled || move.switchMove < 0 ||
        boss.stateFrame < boss.windupHoldAt)
        return false;
    boss.switchRolled = true;
    const float chance = BossSelection::SwitchChance(boss, boss.move);
    if (!(BossRandom(boss) * 100.0f < chance))
        return false;
    LogExtra<160>(boss, "Switch", "to=%s chance=%.0f",
                  boss.table.GetMoves()[static_cast<size_t>(move.switchMove)].name.c_str(),
                  static_cast<double>(chance));
    BossMoveExecutor::Start(frame, move.switchMove, boss.chain);
    return true;
}

StepResult StepPre(BossFrame& frame, const BossMove& move, Vec3 toPlayer, float distance, bool swingType, int kamae) {
    Boss& boss = frame.boss;
    const float progress = move.pre > 0 ? static_cast<float>(boss.stateFrame) / move.pre : 1.0f;
    // 構え（剣先に霞が集まる）は、溜めの揺らぎで止まった後、振るまでいつもの長さの所で出す（駆ける間に F を
    // 跳ばしても出すよう、その F を跨いだかで見る）。
    const int glintAt = move.pre - std::min(kamae, move.pre - 1);
    if (swingType && boss.stateFrame >= glintAt && boss.stateFrame - boss.stateStep < glintAt && boss.windupHold == 0)
        Glint(boss);
    PreMotion(frame, move, progress, toPlayer, distance);
    SideMove(frame, move);
    if (boss.stateFrame >= move.pre) {
        boss.phase = BossActPhase::Act;
        // 駆ける間は 1 tick に 2 F 以上進むことがあるので、越えた分を攻撃中へ持ち越す（ふだんは 0）。
        boss.stateFrame -= move.pre;
        Log(boss, "ActStart");
    }
    return StepResult::Running;
}

void ReleaseNonSwing(BossFrame& frame, const BossMove& move, const BossSegmentProgress& g) {
    Boss& boss = frame.boss;
    if (boss.segmentDone[static_cast<size_t>(g.segment)])
        return;
    boss.segmentDone[static_cast<size_t>(g.segment)] = true;
    if (move.type == BossMoveType::Knife) {
        const Vec3 forward = Forward(boss.yaw);
        Vec3 from = Add(boss.ground, Mul(forward, boss.knifeForward));
        from.y = boss.ground.y + BossPose::RootHeight(boss) + boss.knifeHeight;
        // 動捕の技は、見えている左手の骨の所から出す。
        if (Vec3 hand{}; BossAnimBody::LeftHandPoint(boss, hand))
            from = hand;
        BossWaves::SpawnKnives(frame, boss.move, from, AimDirection(frame, from));
    }
    BossBurnMarks::Released(frame, move, g.hitIndex);
}

StepResult StepAct(BossFrame& frame, const BossMove& move, bool swingType, int kamae) {
    Boss& boss = frame.boss;
    SideMove(frame, move);
    const auto g = BossPose::Progress(boss, move);
    const BossSegment& segment = move.segments[static_cast<size_t>(g.segment)];
    if (!g.hit && swingType && static_cast<size_t>(g.segment + 1) < move.segments.size() &&
        move.segments[static_cast<size_t>(g.segment + 1)].hit &&
        g.tIn >= segment.length - std::min(kamae, segment.length - 1) &&
        g.tIn - boss.stateStep < segment.length - std::min(kamae, segment.length - 1))
        Glint(boss);
    if (g.hit) {
        const BossStrikeData& strike = BossMoveTable::Strike(move, g.hitIndex);
        if (!swingType) {
            ReleaseNonSwing(frame, move, g);
        } else {
            // 追尾するのはボスの振り（向き）。斬撃そのものは追尾しない。
            if (g.tIn <= g.swingLength && strike.homing > 0.0f)
                BossMoveExecutor::FaceRate(frame, strike.homing);
            StepIn(frame, strike, g);
            // 体の回転（表の「体の回転 °」）：振りの速さで体ごと回す。当たりを見る前に回す（刀の当たりも回る）。
            if (move.actSpin != 0.0f && g.hitIndex == 0)
                boss.spin = move.actSpin * BossPose::SwingShare(boss, g.tIn, g.swingLength);
            SwingStep(frame, move, g);
        }
    }
    const float progress = static_cast<float>(boss.stateFrame) / static_cast<float>(std::max(1, boss.actFrames));
    ActMotion(frame, move, g, progress);
    BossSpecialMoves::Act(frame, move, g, progress);
    if (boss.stateFrame >= boss.actFrames) {
        // 回りきった体の回転は向きへ移す（後隙・次の技で回転を 0 に戻しても向きが跳ばない）。
        if (move.actSpin != 0.0f) {
            boss.yaw = WrapPi(boss.yaw + boss.spin);
            boss.spin = 0.0f;
        }
        BossSpinCombo::Settle(boss, move);
        Log(boss, "ActEnd");
        return StepResult::ActFinished;
    }
    return StepResult::Running;
}

StepResult StepPost(BossFrame& frame, const BossMove& move) {
    Boss& boss = frame.boss;
    if (move.type == BossMoveType::Backstep)
        boss.height = 0.0f;
    // 歩きと次の動きのつなぎで立ち止まらないよう、後隙も歩いていた速さを使う。
    if (move.type == BossMoveType::WalkSide || move.type == BossMoveType::WalkIn)
        boss.ground = Add(boss.ground, Mul(boss.velocity, frame.dt));
    BossSpecialMoves::Post(boss, move,
                           static_cast<float>(boss.stateFrame) / static_cast<float>(std::max(1, move.post)));
    if (boss.stateFrame >= move.post) {
        Log(boss, "MoveEnd");
        return StepResult::Finished;
    }
    return StepResult::Running;
}

} // namespace

BossMoveExecutor::StepResult BossMoveExecutor::Step(BossFrame& frame) {
    Boss& boss = frame.boss;
    const BossMove& move = CurrentMove(boss);
    // 溜めの揺らぎの間は前隙の F を進めない：体・剣の構え・踏み込みの時間がそこで止まり、構えたまま待つ。
    // 貫通の型で駆ける間は、駆ける速さの倍で進める（溜めの揺らぎの F は跳び越さない）。回転連撃の型は、前隙を
    // ゆっくり・長い間を速く進める（BossSpinCombo）。
    if (Holding(boss)) {
        --boss.windupHold;
        boss.stateStep = 0;
    } else {
        int step = boss.spinCombo.active ? BossSpinCombo::Advance(boss, move) : BossPierce::Advance(boss);
        if (boss.phase == BossActPhase::Pre && boss.windupHold > 0 && boss.stateFrame < boss.windupHoldAt)
            step = std::min(step, boss.windupHoldAt - boss.stateFrame);
        boss.stateFrame += step;
        boss.stateStep = step;
    }
    UpdateAimFreeze(frame, move);
    // 貫通の型は、刀の当たりと斬撃を見る前に、この tick の所へ駆けておく。
    BossPierce::Step(frame, move);
    // 回転連撃の型は、向き直り（前隙・攻撃中の動き）より先に、この刀の向きを止めるかを決める。
    BossSpinCombo::Step(frame, move);
    // 炎爆の型は、火の玉を育て、掲げている間の向き直りと止める・投げるを決める。
    BossFireOrb::Step(frame, move);
    const Vec3 offset = Sub(PlayerGround(frame), boss.ground);
    const float distance = FlatLength(offset);
    const Vec3 toPlayer = FlatNormalize(offset, Forward(boss.yaw));
    const bool swingType = BossMoveTable::IsSwingType(move.type);
    const int kamae = boss.kamaeFrames;
    if (TryWindupSwitch(frame, move))
        return StepResult::Running;
    StepResult result;
    if (boss.phase == BossActPhase::Pre)
        result = StepPre(frame, move, toPlayer, distance, swingType, kamae);
    else if (boss.phase == BossActPhase::Act)
        result = StepAct(frame, move, swingType, kamae);
    else
        result = StepPost(frame, move);
    ClampToArena(boss, boss.ground);
    return result;
}

void BossMoveExecutor::EnterPost(Boss& boss) {
    boss.phase = BossActPhase::Post;
    // 攻撃中の終わりで呼ぶ。駆ける間に越えた分は後隙へ持ち越す（ふだんは 0）。
    boss.stateFrame = std::max(0, boss.stateFrame - boss.actFrames);
    boss.aimFrozen = false;
}

void BossMoveExecutor::EnterIdle(Boss& boss) {
    BossPierce::Stop(boss);
    BossSpinCombo::Stop(boss);
    BossFireOrb::Stop(boss);
    boss.state = BossState::Idle;
    boss.bladeLit = false;
    boss.aimFrozen = false;
    boss.windupHold = 0;
    boss.move = -1;
    boss.stateFrame = 0;
    boss.idleFrames = 0;
    boss.chain = 0;
    boss.spin = 0.0f;
    boss.strafe = BossRandom(boss) < 0.5f ? 1.0f : -1.0f;
}

void BossMoveExecutor::StepIdle(BossFrame& frame) {
    Boss& boss = frame.boss;
    ++boss.idleFrames;
    boss.height = Lerp(boss.height, 0.0f, kIdleHeightBlend);
    FaceRate(frame, boss.idleTurnRate);
    Vec3 want{};
    if (!boss.testHoldStill && frame.player != nullptr) {
        // 次の行動までの間は、プレイヤーを見たまま横へ歩く（途中でたまに向きを変える）。
        if (boss.idleFrames > kStrafeFlipStart && boss.idleFrames % kStrafeFlipEvery == 0 &&
            BossRandom(boss) < kStrafeFlipChance)
            boss.strafe = -boss.strafe;
        const Vec3 toPlayer = FlatNormalize(Sub(PlayerGround(frame), boss.ground));
        want = Mul(VectorMath::FlatLeft(toPlayer), boss.strafe * boss.walkSpeed);
    }
    boss.velocity = Lerp(boss.velocity, want, kVelocityBlend);
    boss.ground = Add(boss.ground, Mul(boss.velocity, frame.dt));
    ClampToArena(boss, boss.ground);
}

void BossMoveExecutor::Interrupt(Boss& boss) {
    // 貫通の型の回しは、下の回転と同じく向きへ移す（駆けている途中なら、その場で止まる）。
    BossPierce::Stop(boss);
    BossSpinCombo::Stop(boss);
    BossFireOrb::Stop(boss);
    for (auto& swing : boss.swings)
        swing = {};
    boss.segmentDone.clear();
    boss.move = -1;
    boss.chain = 0;
    boss.aimFrozen = false;
    boss.windupHold = 0;
    boss.dashStarted = false;
    boss.dashLanded = false;
    boss.bladeLit = false;
    // 空中（跳躍）で打ち切られたら、その場で地面へ戻す。
    boss.height = 0.0f;
    // 回っている途中で打ち切られたら、その向きのまま止める（見える体が回転の分だけ跳ばない）。
    boss.yaw = WrapPi(boss.yaw + boss.spin);
    boss.spin = 0.0f;
    boss.fx.swordSmoke = false;
    boss.glintFrames = 0;
    boss.velocity = {};
}

} // namespace Project_TD2_2
