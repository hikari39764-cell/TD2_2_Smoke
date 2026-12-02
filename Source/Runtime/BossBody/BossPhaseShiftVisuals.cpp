#include "BossPhaseShiftVisuals.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraViewSnapshot.h"
#include "HIKARI/Project/FluidView.h"
#include "HIKARI/Project/SequenceView.h"
#include "HIKARI/Extend/World.h"
#include "BossBodyFluid.h"
#include "BossBodyFluidIds.h"
#include "BossBodyMath.h"
#include "BossCinematicShared.h"
#include "BossCinematicFx.h"
#include "../Boss/BossFrame.h"
#include "../Common/GameLog.h"
#include "../Boss/BossPhaseShift.h"
#include "../Boss/BossVfx.h"
#include "../Boss/BossShowPlayback.h"
#include "../Burn/BurnField.h"
#include "../Player/Feedback.h"
#include "../Common/FluidChannels.h"
#include "../Common/FieldValues.h"

namespace Project_TD2_2 {
namespace {

using namespace BossBodyMath;
using namespace BossBodyFluidIds;
using BossBodyFluid::Inject;
using Cue = BossShiftCue;

// 演出の間のカメラの動きのぼけの出し元と優先度（ほかの出し元より先に採る）。
constexpr uint64_t kMotionBlurSource = 0x5444324A23ull;
constexpr int32_t kMotionBlurPriority = 20;
// 継ぎ目の煙・腕を伝う火・霧を押す力の数（提出 ID の並びは BossBodyFluidIds.h）。
constexpr int kLeakSeams = 6;
constexpr int kSpreadPoints = 5;
constexpr int kFogPushCount = 8;
// 時間を止める出し元（打ち退け・一閃。ほかの手応えと重ねない）。
constexpr uint64_t kHitStopSource = 0x5444324A21ull;
constexpr uint64_t kSlashStopSource = 0x5444324A22ull;
// 火の先のエフェクト（shiftIgniteEffect）の入力：火花の量（Float 0〜1）。火が剣先に届いた後、消し切るまでの秒。
constexpr const char* kPowerInput = "input.power";
constexpr float kIgniteLingerSeconds = 0.35f;
// 拳の炎・火の先のエフェクトの暈の明るさの入力（Color。Float の入力は、エフェクトの色の倍率に結べない）。
constexpr const char* kGlowInput = "input.glow";
// 拳の炎：刀に触れて燃料を止めた後、残り火が消えて域ごと止めるまでの秒。火が付いた瞬間の爆ぜ（燃料と火花を何倍まで
// 増やすか・引く秒）。
constexpr float kFistLingerSeconds = 0.6f;
constexpr float kFistPop = 3.0f;
constexpr float kFistPopSeconds = 0.12f;
// 拳の中心：手首から、前腕→手の向きへこれだけ先（1 倍の体での m）。
constexpr float kFistReach = 0.30f;
// 画面の星を置く所：拳から太陽の向きへこの距離（太陽を掴むカットのカメラは、拳と太陽を結ぶ線の上にいる）。
constexpr float kSunDistance = 400.0f;
// 太陽へ伸ばす間、星が満ちるのは Reach の前半のこの割合まで。
constexpr float kReachRise = 0.55f;
// 拳の火が燃え上がる長さ (秒) と、Spread が終わるまでに弱める割合。
constexpr float kIgniteRiseSeconds = 0.18f;
constexpr float kIgniteFade = 0.65f;
// 火が回る道（拳 → 袖口 → 肩 → 胸）の、点と点の間の割合と、後ろの点との間隔（道の割合）。
constexpr float kSpreadGap = 0.08f;
// 燃え上がり：Spread のこの進みで（火の先が胸に届くころ）。提出 ID は kFlareBase（胸・腰・外へ膨らませる押し）。
constexpr float kFlareAt = 0.62f;
// 一閃：画面の衝撃の輪が広がる長さ (秒) と、広がり切る大きさ（画面の高さを 1）。2 つ目の遅れ (秒)。
constexpr float kSlashWaveSeconds = 0.5f;
constexpr float kSlashWaveRadius = 1.5f;
constexpr float kSecondShockDelay = 0.14f;
// 刃口の光が一閃の後に引く長さ (秒)。刀光を出す長さ（振りかぶりの終わりから一閃の後まで、秒）。
constexpr float kEdgeFallSeconds = 0.6f;
constexpr float kSwingAfterSeconds = 0.15f;
// 火の輪：出始めの大きさ（広がり切った時に対する割合）と、霧を押す高さ (m)。
constexpr float kRingStart = 0.15f;
constexpr float kFogPushHeight = 0.3f;
// 胴の煙を薄くし始めるまでの秒（打ち退けの拍から）と、薄くなり切るまでの秒。
constexpr float kSlumpSmokeDelay = 0.3f;
constexpr float kSlumpSmokeSeconds = 1.6f;
// 柱を降りる火：胸から足元までを分ける点の数と、足元の高さ (m)。
constexpr int kColumnPoints = 5;
constexpr float kColumnFloor = 0.6f;
// 火の壁：燃える地面を塗り直す秒（毎フレーム塗り直す。演出が止まれば、この秒で消える）と、炎のゆらぎの速さ。
constexpr float kWallPaintSeconds = 0.3f;
constexpr float kWallFlicker = 7.0f;
// 壁に沿って走る炎の塊の間隔（半径の倍）と、地面からの高さ（半径の倍）。
constexpr float kWallBurstStep = 1.1f;
constexpr float kWallBurstLift = 0.45f;
// 一閃の炎の塊：刀身に沿う塊・先へ続ける塊の半径（落ちた所の塊に対する割合）と、先へ続ける間隔（半径の倍）。
constexpr float kBlastAlongShare = 0.5f;
constexpr float kBlastAheadShare = 0.65f;
constexpr float kBlastAheadStep = 1.3f;
// 継ぎ目の煙：脈の速さ（rad/秒）。座り込みの段の初めと終わりで満ちる・引く割合。
constexpr float kLeakPulse = 5.3f;
constexpr float kLeakEdge = 0.15f;

const BossShiftCueTime& CueOf(const BossPhaseShift& shift, Cue cue) { return BossPhaseShiftRules::Cue(shift, cue); }

float Progress(const BossPhaseShift& shift, Cue cue) {
    return BossPhaseShiftRules::CueProgress(shift, cue, shift.state.showSeconds);
}

bool Started(const BossPhaseShift& shift, Cue cue) {
    return BossPhaseShiftRules::CueStarted(shift, cue, shift.state.showSeconds);
}

bool Ended(const BossPhaseShift& shift, Cue cue) {
    const BossShiftCueTime& time = CueOf(shift, cue);
    return time.start >= 0.0f && shift.state.showSeconds >= time.start + time.length;
}

// 拍ごとに 1 度だけ（when が真になった最初のフレーム）。
bool Once(BossPhaseShift& shift, Cue cue, bool when) {
    bool& fired = shift.state.fired[static_cast<size_t>(cue)];
    if (fired || !when)
        return false;
    fired = true;
    return true;
}

// 段の中の重み：始めの edge の割合で満ち、終わりの edge の割合で引く。
float Window(float p, float edge) { return Smooth(p / edge) * (1.0f - Smooth((p - (1.0f - edge)) / edge)); }

// 拳の中心（手首から、前腕→手の向きへ少し先）。
Vec3 FistPoint(const BossBodyPose& pose, const BossBody& body) {
    const Vec3 along = Normalize(Sub(pose.leftHand.position, pose.leftCuff.position), Vec3{0.0f, 1.0f, 0.0f});
    return Add(pose.leftHand.position, Mul(along, kFistReach * body.bodyScale));
}

// 道（点の並び）の上の、割合 u の所。
Vec3 AlongPath(const Vec3* points, int count, float u) {
    const float f = Clamp01(u) * static_cast<float>(count - 1);
    const int i = std::min(count - 2, static_cast<int>(f));
    return Lerp(points[i], points[i + 1], f - static_cast<float>(i));
}

// 火の輪：一閃で出し、広がり切るまで燃料を出し、その後は光を下げて消す（流体の炎は自分で燃え尽きる）。
void UpdateRing(HIKARI::WorldView& world, Boss& boss, BossPhaseShift& shift, float seconds) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    if (state.ringVfx.IsValid() && !world.GetVfx().IsActive(state.ringVfx))
        state.ringVfx = {};
    if (!state.ringVfx.IsValid())
        return;
    state.ringAge += std::max(0.0f, seconds);
    const float fade = state.ringAge - s.shiftRingSeconds;
    if (fade >= s.shiftRingFadeSeconds) {
        BossVfx::StopHandle(world, state.ringVfx);
        return;
    }
    const float grow = Clamp01(state.ringAge / std::max(0.001f, s.shiftRingSeconds));
    const float glow = (fade <= 0.0f ? 1.0f : 1.0f - fade / std::max(0.001f, s.shiftRingFadeSeconds)) *
                       std::clamp(s.shiftRingThinGlow, 0.0f, 1.0f);
    const float spread = VectorMath::EaseOut(grow);
    const float scale = Lerp(kRingStart, 1.0f, spread) * s.shiftRingRadius / std::max(0.01f, boss.ringEffectRadius);
    const Vec3 center{state.origin.x, state.origin.y + boss.ringHeight, state.origin.z};
    BossVfx::Send(world, state.ringVfx, BossVfx::Placed(center, scale), BossVfx::RingParameters(fade <= 0.0f, glow));
}

// 一閃（変わり目でいちばん強い拍）：白黒の閃き・時間の停止・強い揺れ・刀身の光・目の閃き・火の輪・霧を外へ押す。
// 画面の衝撃の輪は Render が毎フレーム出す（地面の細い輪は予告に見えるので出さない）。
void Slash(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, BossBody& body, BossPhaseShift& shift,
           Vec3 impact) {
    const BossPhaseShift& s = shift;
    BossPhaseShiftState& state = shift.state;
    BossCinematicFxState& fx = boss.cinematicFxState;
    if (s.shiftSlashMono)
        BossCinematicFx::MonoFlash(boss);
    fx.accentPending = std::max(fx.accentPending, s.shiftSlashShake);
    fx.glint = std::max(fx.glint, s.shiftSlashGlint);
    BossCinematicFx::EyeFlare(boss);
    // 炎の塊の列（Render が何回かに分けて出す）。
    state.blastLeft = s.shiftSlashBlastRadius > 0.0f ? std::max(1, s.shiftSlashBlastWaves) : 0;
    state.blastWait = 0.0f;
    state.blastAt = impact;
    if (s.shiftSlashHitStopFrames > 0)
        Feedback::RequestHitStop(world, kSlashStopSource ^ object.GetHandle().value, Feedback::kBreakPriority,
                                 s.shiftSlashHitStopFrames, s.shiftSlashHitStopScale);
    body.state.fieldWarm = std::max(body.state.fieldWarm, std::clamp(s.shiftFieldWarm, 0.0f, 1.0f));
    if (s.shiftRingRadius > 0.0f && !!boss.ringEffect.IsSet()) {
        BossVfx::StopHandle(world, state.ringVfx);
        HIKARI::GameProjectVfxPlayRequest play{};
        play.asset = VfxPlayback::Reference(boss.ringEffect);
        const Vec3 center{state.origin.x, state.origin.y + boss.ringHeight, state.origin.z};
        play.transform =
            BossVfx::Placed(center, kRingStart * s.shiftRingRadius / std::max(0.01f, boss.ringEffectRadius));
        play.parameters = BossVfx::RingParameters(true, std::clamp(s.shiftRingThinGlow, 0.0f, 1.0f));
        state.ringVfx = BossVfx::Start(world, play);
        state.ringAge = 0.0f;
    }
    for (int k = 0; k < kFogPushCount && s.shiftFogPush > 0.0f; ++k) {
        const Vec3 out = Forward(kTau * static_cast<float>(k) / static_cast<float>(kFogPushCount));
        const Vec3 point =
            Add(Add(state.origin, Mul(out, s.shiftFogPushRadius * 0.5f)), Vec3{0.0f, kFogPushHeight, 0.0f});
        const auto push = FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Impulse, point,
                                            s.shiftFogPushRadius, out, s.shiftFogPush, FluidChannels::kFog);
        FluidSubmit::Send(world, object.GetHandle(), kFogPushBase + static_cast<uint64_t>(k), push, boss.fluidAccepted);
    }
    GameLog::InfoBounded<160>("Boss", "ShiftSlashFx tick=%llu at=(%.2f,%.2f,%.2f) t=%.2f",
                              static_cast<unsigned long long>(boss.tick), static_cast<double>(impact.x),
                              static_cast<double>(impact.y), static_cast<double>(impact.z),
                              static_cast<double>(state.showSeconds));
}

// 飛ばした時に吸い消す所を覚える：拳・袖口・肩・胸（刀身の炎は刃に付く別の域で、飛ばした先のフェーズ 2 でも燃える）。
void RememberQuench(const BossBody& body, BossPhaseShift& shift, const BossBodyPose& pose) {
    BossPhaseShiftState& state = shift.state;
    int k = 0;
    const auto put = [&](Vec3 at) {
        if (k < static_cast<int>(state.quenchAt.size()))
            state.quenchAt[static_cast<size_t>(k++)] = at;
    };
    put(FistPoint(pose, body));
    put(pose.leftHand.position);
    put(pose.leftCuff.position);
    put(pose.sode[1].position);
    put(pose.torso.position);
    put(Add(pose.torso.position, Vec3{0.0f, 0.8f, 0.0f}));
    state.quenchCount = k;
}

// 飛ばした時：覚えた所の胴の煙の域と場の火の域を、quench の秒数だけ吸い消す。飛ばしたのを見たフレームは skipFrame。
void Quench(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, const BossBody& body,
            BossPhaseShift& shift, float seconds) {
    const BossPhaseShift& s = shift;
    BossPhaseShiftState& state = shift.state;
    state.skipFrame = false;
    if (state.skipped && !state.skipSeen) {
        state.skipSeen = true;
        state.skipFrame = true;
        state.quenchLeft = std::max(0.0f, s.shiftSkipQuenchSeconds);
    }
    if (!(state.quenchLeft > 0.0f) || state.quenchCount <= 0 || !(s.shiftSkipQuenchRate > 0.0f))
        return;
    state.quenchLeft -= std::max(0.0f, seconds);
    for (int k = 0; k < state.quenchCount; ++k) {
        auto sink =
            FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force, state.quenchAt[static_cast<size_t>(k)],
                              std::max(0.05f, s.shiftSkipQuenchRadius * body.bodyScale), {}, 0.0f,
                              FluidChannels::kBodyFire | FluidChannels::kFire);
        sink.absorption = std::min(1000.0f, s.shiftSkipQuenchRate);
        FluidSubmit::Send(world, object.GetHandle(), kQuenchBase + static_cast<uint64_t>(k), sink, boss.fluidAccepted);
    }
}

void HitFall(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, BossBody& body, BossPhaseShift& shift,
             const BossBodyPose& pose) {
    const BossPhaseShift& s = shift;
    BossCinematicFxState& fx = boss.cinematicFxState;
    const float scale = body.bodyScale;
    const uint64_t owner = object.GetHandle().value;
    // 打ち退け：時間を一瞬止め、揺らす。
    if (Once(shift, Cue::Hit, Started(shift, Cue::Hit))) {
        if (s.shiftHitStopFrames > 0)
            Feedback::RequestHitStop(world, kHitStopSource ^ owner, Feedback::kBreakPriority, s.shiftHitStopFrames,
                                     s.shiftHitStopScale);
        fx.accentPending = std::max(fx.accentPending, s.shiftHitShake);
        // 胴の煙が、打たれた勢いで体から弾け出る（向きの無い衝撃＝外へ広がる）。
        Inject(world, object, boss, kHitBurstId, HIKARI::GameProjectFluidInteractionKind::Impulse, pose.torso.position,
               {}, s.shiftHitBurst, s.shiftHitBurstRadius * scale, 0.0f);
    }

    // 崩れ落ちる：刀が地面を打つ瞬間に揺らし、胴の煙が弾ける。
    if (Once(shift, Cue::Fall, Started(shift, Cue::Fall))) {
        fx.accentPending = std::max(fx.accentPending, s.shiftFallShake);
        Inject(world, object, boss, kFallBurstId, HIKARI::GameProjectFluidInteractionKind::Impulse, pose.torso.position,
               {}, s.shiftFallBurst, s.shiftHitBurstRadius * scale, 0.0f);
    }
}

void Blur(HIKARI::WorldView& world, HIKARI::ObjectView object, BossPhaseShift& shift) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    const uint64_t owner = object.GetHandle().value;
    // カメラの動きのぼけ：演出の間は強め、渡しの間はゲームのカメラへ戻るのに合わせて弱める。
    if (s.shiftMotionBlur && world.GetCamera().IsValid()) {
        const float weight =
            state.beat == BossShiftBeat::Settle
                ? 1.0f - Smootherstep(BossCinematicShared::SettleBySeconds(state.settleClock, s.shiftSettleSeconds))
                : 1.0f;
        if (weight > 0.0f)
            Feedback::SubmitMotionBlur(world, kMotionBlurSource ^ owner, kMotionBlurPriority, weight,
                                       s.shiftMotionBlurShutterDegrees, s.shiftMotionBlurMaxPixels);
    }
}

void SeamLeak(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, BossBody& body, BossPhaseShift& shift,
              const BossBodyPose& pose) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    const float t = state.showSeconds;
    const float scale = body.bodyScale;
    // 座り込み：鎧の継ぎ目（襟の左右・肩・袖口）から黒い煙が漏れる。
    if (Started(shift, Cue::Leak) && !Ended(shift, Cue::Leak) && s.shiftLeakDensity > 0.0f) {
        const float leak = s.shiftLeakDensity * Window(Progress(shift, Cue::Leak), kLeakEdge);
        const Vec3 center = pose.torso.position;
        const float radius = s.shiftLeakRadius * scale;
        int k = 0;
        const auto seam = [&](Vec3 at, float share) {
            const Vec3 out = Normalize(Add(FlatNormalize(Sub(at, center), Forward(state.yaw)), Vec3{0.0f, 0.6f, 0.0f}));
            const float pulse = 0.75f + 0.25f * std::sin(t * kLeakPulse + 1.7f * static_cast<float>(k));
            if (k < kLeakSeams)
                Inject(world, object, boss, kLeakBase + static_cast<uint64_t>(k++),
                       HIKARI::GameProjectFluidInteractionKind::Emit, at, Mul(out, s.shiftLeakSpeed),
                       leak * share * pulse, radius, 0.0f);
        };
        for (float side : {1.0f, -1.0f}) {
            const Vec3 collar =
                Mul({body.bodyFireCollar.x * side, body.bodyFireCollar.y, body.bodyFireCollar.z}, pose.torso.scale);
            seam(Add(pose.torso.position, Rotate(pose.torso.rotation, collar)), 1.0f);
        }
        seam(pose.sode[0].position, 0.8f);
        seam(pose.sode[1].position, 0.8f);
        seam(pose.rightCuff.position, 0.6f);
        seam(pose.leftCuff.position, 0.6f);
    }
}

void SunGrab(HIKARI::WorldView& world, Boss& boss, BossPhaseShift& shift, float dt, Vec3 fist) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    BossCinematicFxState& fx = boss.cinematicFxState;
    const float t = state.showSeconds;
    // 太陽へ伸ばす：太陽の所の画面の星が強まり、握るにつれて拳に隠れて消える。カメラの前にある時だけ（太陽を掴む
    // カット）。
    if (state.sunValid && Started(shift, Cue::Reach) && !Ended(shift, Cue::Grab)) {
        float star = s.shiftReachStar * Smooth(Progress(shift, Cue::Reach) / kReachRise);
        if (Started(shift, Cue::Grab))
            star *= 1.0f - Smooth(Progress(shift, Cue::Grab));
        // 星は本当の太陽の所（カメラから太陽の向き）に出す：指の間から見える太陽に光の筋を足し、握るにつれて消える。
        HIKARI::GameProjectCameraPose film{};
        const bool read = world.GetCamera().GetRenderedPose(film);
        const Vec3 point = Add(read ? film.eye : fist, Mul(state.sunDirection, kSunDistance));
        const bool ahead = read && Dot(state.sunDirection, Normalize(Sub(film.target, film.eye))) > 0.0f;
        if (ahead && star > 0.0f) {
            fx.postStar = std::max(fx.postStar, star);
            fx.postStarPoint = point;
            fx.postStarPointValid = true;
        }
    }
    // 掴む（握り終えた所）：光を拳へ吸い込む輪・小さな揺れ・画が一瞬暗くなる。ここから場の色が変わり、拳が燃える。
    if (Once(shift, Cue::Grab, Ended(shift, Cue::Grab))) {
        state.grabLeft = s.shiftGrabShockSeconds;
        state.dimLeft = s.shiftGrabDimSeconds;
        fx.accentPending = std::max(fx.accentPending, s.shiftGrabShake);
        GameLog::InfoBounded<160>("Boss", "ShiftGrabFx tick=%llu fist=(%.2f,%.2f,%.2f) t=%.2f",
                                  static_cast<unsigned long long>(boss.tick), static_cast<double>(fist.x),
                                  static_cast<double>(fist.y), static_cast<double>(fist.z), static_cast<double>(t));
    }
    if (state.grabLeft > 0.0f) {
        state.grabLeft = std::max(0.0f, state.grabLeft - dt);
        const float k = state.grabLeft / std::max(0.01f, s.shiftGrabShockSeconds);
        fx.postShock = std::max(fx.postShock, s.shiftGrabShock * Smooth(k / 0.3f));
        fx.postShockRadius = s.shiftGrabShockRadius * k * k;
        fx.postShockAt = fist;
    }
    if (state.dimLeft > 0.0f) {
        state.dimLeft = std::max(0.0f, state.dimLeft - dt);
        fx.dimPending =
            std::max(fx.dimPending, s.shiftGrabDim * Smooth(state.dimLeft / std::max(0.01f, s.shiftGrabDimSeconds)));
    }
}

void FistSpread(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, BossBody& body, BossPhaseShift& shift,
                const BossBodyPose& pose, Vec3 fist) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    const float t = state.showSeconds;
    const float scale = body.bodyScale;
    // 拳の火：握った所で火が付き、燃え上がって、火が回るにつれて弱まる（袖口の火の舌に引き継ぐ）。
    if (Started(shift, Cue::Ignite) && !Ended(shift, Cue::Spread) && s.shiftFistFuel > 0.0f) {
        const BossShiftCueTime& ignite = CueOf(shift, Cue::Ignite);
        const float rise = Smooth((t - ignite.start) / kIgniteRiseSeconds);
        const float fade = 1.0f - kIgniteFade * Smooth(Progress(shift, Cue::Spread));
        Inject(world, object, boss, kFistId, HIKARI::GameProjectFluidInteractionKind::Fuel, fist, {0.0f, 0.9f, 0.0f},
               s.shiftFistFuel * rise * fade, s.shiftFistFuelRadius * scale, s.shiftFistFuelHeat);
    }
    // 場の色：掴んでから変わっていく。
    state.fieldFloor = std::max(state.fieldFloor, s.shiftFieldWarm * Smooth(Progress(shift, Cue::Field)));
    // 火が回る：拳 → 袖口 → 肩 → 胸へ火の先が進み（その後ろに 3 つの点で燃料）、胴の煙の火が上がる。
    if (Started(shift, Cue::Spread)) {
        const float p = Progress(shift, Cue::Spread);
        state.fireFloor = std::max(state.fireFloor, s.shiftSpreadFire * Smooth((p - 0.35f) / 0.65f));
        if (!Ended(shift, Cue::Spread) && s.shiftSpreadFuel > 0.0f) {
            const Vec3 path[4] = {fist, pose.leftCuff.position, pose.sode[1].position, pose.torso.position};
            const float front = Smooth(p);
            for (int k = 0; k < kSpreadPoints; ++k) {
                const float u = front - kSpreadGap * static_cast<float>(k);
                if (u < 0.0f)
                    break;
                Inject(world, object, boss, kSpreadBase + static_cast<uint64_t>(k),
                       HIKARI::GameProjectFluidInteractionKind::Fuel, AlongPath(path, 4, u), {0.0f, 0.7f, 0.0f},
                       s.shiftSpreadFuel / kSpreadPoints * Window(p, 0.1f), s.shiftFistFuelRadius * scale,
                       s.shiftFistFuelHeat);
            }
        }
    }
}

// 拳の炎：太陽を掴んだ時から、拳に付いて動く細かい格子の域のエフェクトで炎を出す。刀に触れたら燃料を止め（火は刀へ
// 移る）、残り火が消えた頃に域ごと止める（描く流体の域を増やしたままにしない）。域は、手を太陽へ伸ばし始めた時から
// 燃料なしで開けておく（域を開くフレームは重く、掴む瞬間に開くと画が一瞬止まる）。
void FistFire(HIKARI::WorldView& world, BossPhaseShift& shift, Vec3 fist, float dt) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    const bool open = Started(shift, Cue::Reach) && !Started(shift, Cue::Fuse);
    const bool held = Started(shift, Cue::Ignite) && !Started(shift, Cue::Fuse);
    state.fistLeft = held ? kFistLingerSeconds : std::max(0.0f, state.fistLeft - dt);
    if ((!open && !(state.fistLeft > 0.0f)) || !s.shiftFistEffect.IsSet() || !(s.shiftFistAmount > 0.0f)) {
        BossVfx::StopHandle(world, state.fistVfx);
        return;
    }
    // 火が付いた瞬間は、燃料と火花を短い間だけ増やす（爆ぜ）。
    const float since = state.showSeconds - CueOf(shift, Cue::Ignite).start;
    const float rise = Smooth(since / kIgniteRiseSeconds);
    const float pop = 1.0f + kFistPop * std::exp(-std::max(0.0f, since) / kFistPopSeconds);
    const float glow = held ? rise : state.fistLeft / kFistLingerSeconds;
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, BossVfx::kAmountInput, held ? s.shiftFistAmount * rise * pop : 0.0f);
    VfxParameters::SetColor(parameters, kGlowInput, {glow, glow, glow});
    BossVfx::StartOrSend(world, state.fistVfx, VfxPlayback::Reference(s.shiftFistEffect), BossVfx::Placed(fist, 1.0f),
                         parameters);
}

void ColumnFlare(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, BossBody& body, BossPhaseShift& shift,
                 const BossBodyPose& pose, float dt) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    BossCinematicFxState& fx = boss.cinematicFxState;
    const float scale = body.bodyScale;
    // 胴の煙の柱へ火が降りる：胸から足元へ、火の先が Spread の進みで降り、その後ろに燃料を出す（黒い煙が燃えて
    // 炎になる）。
    // 回り切った後も、演出の終わりまで、弱めて燃やし続ける（立ち上がる時・刀を拭う時も、体が燃えて見える）。
    const Vec3 columnTop = pose.torso.position;
    const Vec3 columnFoot{body.anim.hipsSeen ? body.anim.hipsWorld.x : columnTop.x, state.origin.y + kColumnFloor,
                          body.anim.hipsSeen ? body.anim.hipsWorld.z : columnTop.z};
    if (Started(shift, Cue::Spread) && s.shiftColumnFuel > 0.0f) {
        const bool spreading = !Ended(shift, Cue::Spread);
        const float p = Progress(shift, Cue::Spread);
        const float front = spreading ? Smooth((p - 0.2f) / 0.7f) : 1.0f;
        // 回っている間は、段の初めと終わりで満ち引きする。終わりは、燃やし続ける割合までで止める。
        const float sustain = std::clamp(s.shiftColumnSustain, 0.0f, 1.0f);
        const float level = spreading ? std::max(Window(p, 0.12f), sustain * Smooth((p - 0.5f) / 0.5f)) : sustain;
        for (int k = 0; k < kColumnPoints; ++k) {
            const float u = (static_cast<float>(k) + 0.5f) / kColumnPoints;
            if (u > front)
                break;
            Inject(world, object, boss, kColumnBase + static_cast<uint64_t>(k),
                   HIKARI::GameProjectFluidInteractionKind::Fuel, Lerp(columnTop, columnFoot, u), {0.0f, 1.4f, 0.0f},
                   s.shiftColumnFuel / kColumnPoints * level, s.shiftColumnFuelRadius * scale, s.shiftFistFuelHeat);
        }
    }
    // 燃え上がり：火の先が胸に届いた所で、胴の煙の柱が一気に燃え上がる（この拍の見せ場）。胸と腰へ燃料を入れ、炎を外へ
    // 少し膨らませ、小さく揺らし、火の粉をしばらく増やす。
    if (!state.flared && Started(shift, Cue::Spread) && Progress(shift, Cue::Spread) >= kFlareAt) {
        state.flared = true;
        state.flareLeft = s.shiftFlareSeconds;
        state.embersLeft = s.shiftFlareEmbersSeconds;
        fx.accentPending = std::max(fx.accentPending, s.shiftFlareShake);
        if (s.shiftFlarePush > 0.0f)
            Inject(world, object, boss, kFlareBase + 2, HIKARI::GameProjectFluidInteractionKind::Impulse, columnTop, {},
                   s.shiftFlarePush, s.shiftFlareRadius * scale * 1.6f, 0.0f);
    }
    if (state.flareLeft > 0.0f && s.shiftFlareFuel > 0.0f) {
        // 出始めが最大で、引いて行く。
        const float k = Smooth(state.flareLeft / std::max(0.01f, s.shiftFlareSeconds) / 0.7f);
        Inject(world, object, boss, kFlareBase, HIKARI::GameProjectFluidInteractionKind::Fuel, columnTop,
               {0.0f, 2.2f, 0.0f}, s.shiftFlareFuel * k, s.shiftFlareRadius * scale, s.shiftFistFuelHeat);
        Inject(world, object, boss, kFlareBase + 1, HIKARI::GameProjectFluidInteractionKind::Fuel,
               Lerp(columnTop, columnFoot, 0.45f), {0.0f, 2.6f, 0.0f}, s.shiftFlareFuel * 0.7f * k,
               s.shiftFlareRadius * scale, s.shiftFistFuelHeat);
    }
    state.flareLeft = std::max(0.0f, state.flareLeft - dt);
    state.embersLeft = std::max(0.0f, state.embersLeft - dt);
    // 燃え上がりのエフェクト：燃え上がった時に胸で出し、その後は胸に付けて動かす（燃えている体の灯が、鎧と地面を
    // 照らし続ける）。灯は、カメラをゲームのカメラへ渡す間に消す。
    if (state.flared && !!s.shiftFlareEffect.IsSet()) {
        const float kept =
            state.beat == BossShiftBeat::Settle
                ? 1.0f - Smootherstep(BossCinematicShared::SettleBySeconds(state.settleClock, s.shiftSettleSeconds))
                : 1.0f;
        const float glow = s.shiftBurnLight * kept;
        HIKARI::GameProjectVfxParameterOverrides parameters{};
        VfxParameters::SetColor(parameters, kGlowInput, {glow, glow, glow});
        BossVfx::StartOrSend(world, state.flareVfx, VfxPlayback::Reference(s.shiftFlareEffect),
                             BossVfx::Placed(columnTop, 1.0f), parameters);
    }
    // 目：拳の火が兜に届くころ、ふだんの色から橙赤へ。
    state.eyesHeat = std::max(state.eyesHeat, Smooth(Progress(shift, Cue::Eyes)));
}

void BladeFuse(HIKARI::WorldView& world, Boss& boss, const BossBody& body, BossPhaseShift& shift,
               const BossBodyPose& pose, float dt) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    // 刀に火を移す：左手が刃に触れた所（touchShare）まで一度に灯り、そこから火の先が剣先へ進む。刀身の炎そのものは、
    // 刃に付いて動く流体の域が、届いた割合（BossBodyPose::bladeFireReach）まで出す（BossBodyAccents の BladeFire）。
    if (Once(shift, Cue::Fuse, Started(shift, Cue::Fuse)))
        boss.cinematicFxState.accentPending = std::max(boss.cinematicFxState.accentPending, s.shiftFuseShake);
    if (Started(shift, Cue::Fuse) && !state.bladeDone) {
        const float p = Progress(shift, Cue::Fuse);
        const float front = std::pow(p, std::max(0.01f, s.shiftFusePower));
        state.bladeLit = std::max(state.bladeLit, Lerp(Clamp01(s.shiftFuseTouchShare), 1.0f, front));
        if (p >= 1.0f) {
            state.bladeDone = true;
            state.igniteLeft = kIgniteLingerSeconds;
        }
    }
    // 火の先に付いて動くエフェクト（火花と光）：火の先の所に、刃の向きで置く。剣先に届いたら、弱めて消す。
    const bool running = state.bladeLit > 0.0f && (!state.bladeDone || state.igniteLeft > 0.0f);
    if (running && !!s.shiftIgniteEffect.IsSet()) {
        const Vec3 blade = Rotate(pose.sword.rotation, {0.0f, 0.0f, 1.0f});
        const Vec3 edge = Rotate(pose.sword.rotation, {0.0f, -1.0f, 0.0f});
        const float reach = VisibleBladeReach(boss, body);
        const float from = reach * std::clamp(body.bodyBladeFromShare, 0.0f, 0.9f);
        const Vec3 at = Add(pose.sword.position, Mul(blade, Lerp(from, reach, Clamp01(state.bladeLit))));
        const float power = state.bladeDone ? Clamp01(state.igniteLeft / kIgniteLingerSeconds) : 1.0f;
        HIKARI::GameProjectVfxParameterOverrides parameters{};
        VfxParameters::SetFloat(parameters, kPowerInput, power);
        VfxParameters::SetColor(parameters, kGlowInput, {power, power, power});
        BossVfx::StartOrSend(world, state.igniteVfx, VfxPlayback::Reference(s.shiftIgniteEffect),
                             BossVfx::Placed(at, 1.0f, BasisRotation(blade, edge)), parameters);
    } else {
        BossVfx::StopHandle(world, state.igniteVfx);
    }
    state.igniteLeft = std::max(0.0f, state.igniteLeft - dt);
}

void FireWall(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, BossPhaseShift& shift, Vec3 wallCenter,
              Vec3 across, float dt) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    const float t = state.showSeconds;
    // 立ち上がり：壁の炎（下の燃料）が育つには間が要るので、立ち上がる瞬間に、真ん中から左右へ炎の塊を壁に沿って
    // 走らせる（壁の形と高さが一度に見える）。
    if (Once(shift, Cue::Wall, Started(shift, Cue::Wall)) && s.shiftWallRiseRadius > 0.0f)
        state.wallRise = 0.0f;
    if (state.wallRise >= 0.0f) {
        const float step = std::max(0.3f, s.shiftWallRiseRadius * kWallBurstStep);
        const float from = state.wallRise;
        state.wallRise += dt * s.shiftWallRiseSpeed;
        const Vec3 lift{0.0f, s.shiftWallRiseRadius * kWallBurstLift, 0.0f};
        for (float d = std::ceil(from / step) * step; d < state.wallRise && d <= s.shiftWallHalfWidth; d += step) {
            for (float side : {1.0f, -1.0f}) {
                // 真ん中の塊は 1 つだけ。
                if (d > 0.0f || side > 0.0f)
                    BurnFieldAccess::AddBlast(world, Add(Add(wallCenter, Mul(across, side * d)), lift),
                                              s.shiftWallRiseRadius, BurnBlastKind::Hit);
            }
        }
        if (state.wallRise > s.shiftWallHalfWidth)
            state.wallRise = -1.0f;
    }
    // 火の壁：左手を前へ払った後、ボスの正面（舞台の正面へ wallDistance）に、真ん中から左右へ炎が立ち上がる。
    // 地面は燃える地面として塗り（毎フレーム短い秒で塗り直す）、その上へ熱い燃料を吹き上げて壁の高さにする。
    // 一閃までで、一閃で爆ぜる。
    if (Started(shift, Cue::Wall) && !Started(shift, Cue::Slash)) {
        const float grow = Smooth((t - CueOf(shift, Cue::Wall).start) / std::max(0.05f, s.shiftWallRiseSeconds));
        const float half = s.shiftWallHalfWidth * grow;
        if (s.shiftWallPaintWidth > 0.0f && half > 0.2f)
            BurnFieldAccess::PaintSegment(world, Sub(wallCenter, Mul(across, half)), Add(wallCenter, Mul(across, half)),
                                          s.shiftWallPaintWidth, kWallPaintSeconds);
        const int points = std::clamp(s.shiftWallPoints, 0, 16);
        for (int k = 0; k < points; ++k) {
            const float u = (static_cast<float>(k) + 0.5f) / static_cast<float>(points) * 2.0f - 1.0f;
            const float flicker = 0.8f + 0.2f * std::sin(t * kWallFlicker + 1.9f * static_cast<float>(k));
            const Vec3 at = Add(Add(wallCenter, Mul(across, u * half)), Vec3{0.0f, s.shiftWallFuelRadius * 0.6f, 0.0f});
            Inject(world, object, boss, kWallBase + static_cast<uint64_t>(k),
                   HIKARI::GameProjectFluidInteractionKind::Fuel, at, {0.0f, s.shiftWallFuelRise, 0.0f},
                   s.shiftWallFuel * grow * flicker, s.shiftWallFuelRadius, s.shiftWallFuelHeat, FluidChannels::kFire);
        }
    }
}

void SlashBlast(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, BossBody& body, BossPhaseShift& shift,
                float dt, Vec3 grip, Vec3 blade, float reach, Vec3 wallCenter, Vec3 across) {
    BossPhaseShiftState& state = shift.state;
    const BossPhaseShift& s = shift;
    BossCinematicFxState& fx = boss.cinematicFxState;
    const float t = state.showSeconds;
    // 一閃：剣先が地面に当たった所で、閃光・停止・揺れ・火の輪・霧を押す。画面の衝撃の輪は、そこから広がる。
    const BossShiftCueTime& slash = CueOf(shift, Cue::Slash);
    const Vec3 tip = Add(grip, Mul(blade, reach));
    if (Once(shift, Cue::Slash, Started(shift, Cue::Slash))) {
        Slash(world, object, boss, body, shift, Vec3{tip.x, state.origin.y, tip.z});
        state.blastAlong = FlatNormalize(blade, Forward(state.yaw));
        state.blastReach = FlatLength(Sub(tip, grip));
        state.wallBurst = Started(shift, Cue::Wall) && s.shiftWallBurstRadius > 0.0f ? 0.0f : -1.0f;
    }
    // 火の壁が爆ぜる：剣先の落ちた所（を壁の線へ写した所）から、壁に沿って左右へ炎の塊が走る。
    if (state.wallBurst >= 0.0f) {
        const float step = std::max(0.3f, s.shiftWallBurstRadius * kWallBurstStep);
        const float from = state.wallBurst;
        state.wallBurst += dt * s.shiftWallBurstSpeed;
        const float hit =
            std::clamp(Dot(Sub(state.blastAt, wallCenter), across), -s.shiftWallHalfWidth, s.shiftWallHalfWidth);
        const Vec3 lift{0.0f, s.shiftWallBurstRadius * kWallBurstLift, 0.0f};
        for (float d = std::ceil(from / step) * step; d < state.wallBurst; d += step) {
            if (d <= 0.0f)
                continue;
            for (float side : {1.0f, -1.0f}) {
                const float x = hit + side * d;
                if (std::abs(x) <= s.shiftWallHalfWidth)
                    BurnFieldAccess::AddBlast(world, Add(Add(wallCenter, Mul(across, x)), lift), s.shiftWallBurstRadius,
                                              BurnBlastKind::Hit);
            }
        }
        if (state.wallBurst > 2.0f * s.shiftWallHalfWidth)
            state.wallBurst = -1.0f;
    }
    // 一閃の炎の塊：落ちた所に大きい塊、刀身に沿って地面に小さい塊、剣先の先へ続く塊を、何回かに分けて出す。
    if (state.blastLeft > 0) {
        state.blastWait -= dt;
        if (state.blastWait <= 0.0f) {
            state.blastWait = std::max(0.01f, s.shiftSlashBlastInterval);
            --state.blastLeft;
            const float radius = s.shiftSlashBlastRadius;
            const Vec3 at = Add(state.blastAt, Vec3{0.0f, radius * 0.4f, 0.0f});
            BurnFieldAccess::AddBlast(world, at, radius, BurnBlastKind::Hit);
            for (int k = 0; k < s.shiftSlashBlastAlong; ++k) {
                const float back =
                    state.blastReach * (static_cast<float>(k) + 0.5f) / std::max(1, s.shiftSlashBlastAlong);
                BurnFieldAccess::AddBlast(world, Sub(at, Mul(state.blastAlong, back)), radius * kBlastAlongShare,
                                          BurnBlastKind::Hit);
            }
            for (int k = 0; k < s.shiftSlashBlastAhead; ++k)
                BurnFieldAccess::AddBlast(
                    world, Add(at, Mul(state.blastAlong, radius * kBlastAheadStep * static_cast<float>(k + 1))),
                    radius * kBlastAheadShare, BurnBlastKind::Hit);
        }
    }
    if (slash.start >= 0.0f && t >= slash.start && s.shiftSlashShock > 0.0f) {
        const float age = t - slash.start;
        const auto wave = [&](float delay, float strength) {
            const float u = (age - delay) / kSlashWaveSeconds;
            if (u < 0.0f || u >= 1.0f || strength <= fx.postShock)
                return;
            fx.postShock = strength * (1.0f - Smooth(u));
            fx.postShockRadius = kSlashWaveRadius * (VectorMath::EaseOut(u));
            fx.postShockAt = Vec3{tip.x, state.origin.y, tip.z};
        };
        wave(0.0f, s.shiftSlashShock);
        wave(kSecondShockDelay, s.shiftSlashShockSecond);
    }
}

} // namespace

void BossPhaseShiftVisuals::Advance(HIKARI::WorldView& world, BossBody& look, BossPhaseShift* shift, float seconds) {
    if (shift == nullptr)
        return;
    BossPhaseShiftState& state = shift->state;
    const BossPhaseShift& s = *shift;
    const float dt = std::max(0.0f, seconds);
    // 遅く流す区間は演出の資産の速さの軌道が受け持つ（エンジンが資産の時計を変える）。ここは資産を流す基の速さだけ。
    const float rate = BossShowPlayback::ClampRate(s.shiftPlaybackRate);
    switch (state.beat) {
    case BossShiftBeat::Show:
        if (!BossCinematicShared::FollowSequence(
                world, state, dt, rate,
                "[BossPhaseShift] 演出の資産の時刻が進みません（演出の機能が切ってある？）。ゲームの時間で流します"))
            state.showSeconds += dt * rate;
        break;
    case BossShiftBeat::Settle:
        state.showSeconds += dt * rate;
        state.settleClock += dt;
        break;
    default: break;
    }
    // 骨格の体にクリップを頼む（演技と渡しの間。飛ばした後は頼まない＝待機へ混ぜて戻る）。姿の層はエンジンの動画の
    // 更新が次のフレームに読むので、もう 1 歩先の時刻を頼む（カメラと同じ時刻の姿が描かれる。登場と同じ）。
    look.anim.cinematicBlendOut = s.shiftClipBlendOutSeconds;
    if ((state.beat == BossShiftBeat::Show || state.beat == BossShiftBeat::Settle) && !state.skipped) {
        const BossShiftCueTime& anim = CueOf(*shift, Cue::Anim);
        look.anim.cinematicClip = s.shiftClip;
        look.anim.cinematicNormalized =
            Clamp01((state.showSeconds + dt * rate - anim.start) / std::max(0.01f, anim.length));
    } else {
        look.anim.cinematicClip.clear();
    }
    BossCinematicShared::KeepFilmPose(world, state, state.beat == BossShiftBeat::Show && !state.skipped);
}

float BossPhaseShiftVisuals::FireFloor(const BossPhaseShift* shift) {
    return BossPhaseShiftRules::Cinematic(shift) ? Clamp01(shift->state.fireFloor) : 0.0f;
}

float BossPhaseShiftVisuals::SmokeScale(const BossPhaseShift* shift) {
    if (!BossPhaseShiftRules::Pinned(shift) || shift->state.skipped)
        return 1.0f;
    const BossShiftCueTime& hit = CueOf(*shift, Cue::Hit);
    const float t = shift->state.showSeconds;
    const float down = hit.start >= 0.0f ? Smooth((t - hit.start - kSlumpSmokeDelay) / kSlumpSmokeSeconds) : 1.0f;
    const float up = Smooth(Progress(*shift, Cue::Spread));
    return Lerp(1.0f, std::clamp(shift->shiftSlumpSmoke, 0.0f, 1.0f), down * (1.0f - up));
}

float BossPhaseShiftVisuals::BurnBoost(const BossPhaseShift* shift) {
    if (!BossPhaseShiftRules::Cinematic(shift) || shift->state.embersLeft <= 0.0f)
        return 1.0f;
    const BossPhaseShift& s = *shift;
    return Lerp(1.0f, std::max(1.0f, s.shiftFlareEmbers),
                Smooth(shift->state.embersLeft / std::max(0.01f, s.shiftFlareEmbersSeconds)));
}

float BossPhaseShiftVisuals::FieldFloor(const BossPhaseShift* shift) {
    return BossPhaseShiftRules::Cinematic(shift) ? Clamp01(shift->state.fieldFloor) : 0.0f;
}

HIKARI::GameProjectTransform BossPhaseShiftVisuals::SmokeBody(const BossPhaseShift* shift, const BossBody& look,
                                                              const HIKARI::GameProjectTransform& body) {
    if (!BossPhaseShiftRules::Pinned(shift) || !look.anim.smokePivotValid)
        return body;
    // 腰をなめらかに追った所（細かい揺れは追わない。BossBodyVisuals の StepSmokeTilt）。
    HIKARI::GameProjectTransform out = body;
    out.position.x = look.anim.smokePivot.x;
    out.position.z = look.anim.smokePivot.z;
    return out;
}

void BossPhaseShiftVisuals::ApplyPose(Boss& boss, BossPhaseShift* shift, BossBodyPose& pose) {
    if (!BossPhaseShiftRules::Cinematic(shift))
        return;
    const BossPhaseShift& s = *shift;
    const BossPhaseShiftState& state = shift->state;
    const bool phaseTwo = BossBodyMath::PhaseTwoLook(boss);
    // 刀の炎：左手が刃に触れた時から。火の先が剣先に届くまでは、届いた所まで。目：熱さで混ぜる。
    pose.bladeHot = phaseTwo || state.bladeLit > 0.0f;
    // 刀身の炎の域は、打ち退けの時間の停止の間に開けておく（開くフレームは 150〜200 ms 掛かることがあり、止まった画の
    // 中なら見えない。刃に触れる瞬間に開くと、見せ場で画が一瞬止まる）。
    pose.bladeFireOpen = Started(*shift, Cue::Hit);
    if (state.bladeLit > 0.0f && !state.bladeDone)
        pose.bladeFireReach = Clamp01(state.bladeLit);
    pose.eyesHeat = phaseTwo ? 1.0f : state.eyesHeat;
    // 振りかぶり：刃口の光・体を包む気配・画の張りつめが高まり、振り下ろしで刀光を引く。一閃の後は引く。
    BossCinematicFxState& fx = boss.cinematicFxState;
    const float t = state.showSeconds;
    // 刀に火を移す：触れた瞬間に刃口が光り、火が剣先へ届くまでに引く。
    if (Started(*shift, Cue::Fuse) && !state.bladeDone)
        fx.bladeEdge = std::max(fx.bladeEdge, s.shiftFuseEdge * (1.0f - Smooth(Progress(*shift, Cue::Fuse))));
    const BossShiftCueTime& slash = CueOf(*shift, Cue::Slash);
    if (Started(*shift, Cue::Charge) && (slash.start < 0.0f || t < slash.start)) {
        const float c = Smooth(Progress(*shift, Cue::Charge));
        fx.bladeEdge = std::max(fx.bladeEdge, s.shiftChargeEdge * c);
        fx.aura = std::max(fx.aura, s.shiftChargeAura * c);
        fx.tensionPending = std::max(fx.tensionPending, s.shiftChargeTension * c);
    }
    if (Ended(*shift, Cue::Charge) && slash.start >= 0.0f && t < slash.start + kSwingAfterSeconds)
        fx.bladeSwing = true;
    if (slash.start >= 0.0f && t >= slash.start)
        fx.bladeEdge =
            std::max(fx.bladeEdge, s.shiftChargeEdge * (1.0f - Smooth((t - slash.start) / kEdgeFallSeconds)));
}

void BossPhaseShiftVisuals::Render(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, BossBody& body,
                                   BossPhaseShift* shift, const BossBodyPose& pose, float seconds) {
    if (shift == nullptr)
        return;
    BossPhaseShiftState& state = shift->state;
    const float dt = std::max(0.0f, seconds);
    UpdateRing(world, boss, *shift, dt);
    Quench(world, object, boss, body, *shift, dt);
    if (!BossPhaseShiftRules::Pinned(shift) || state.skipped) {
        BossVfx::StopHandle(world, state.igniteVfx);
        BossVfx::StopHandle(world, state.fistVfx);
        BossVfx::StopHandle(world, state.flareVfx);
        return;
    }
    RememberQuench(body, *shift, pose);
    BossCinematicFxState& fx = boss.cinematicFxState;
    for (BossCinematicFxState::Shock& shock : fx.shocks)
        shock.delay -= dt;
    const Vec3 fist = FistPoint(pose, body);
    HitFall(world, object, boss, body, *shift, pose);
    Blur(world, object, *shift);
    SeamLeak(world, object, boss, body, *shift, pose);
    SunGrab(world, boss, *shift, dt, fist);
    FistSpread(world, object, boss, body, *shift, pose, fist);
    FistFire(world, *shift, fist, dt);
    ColumnFlare(world, object, boss, body, *shift, pose, dt);
    BladeFuse(world, boss, body, *shift, pose, dt);
    const Vec3 grip = pose.sword.position;
    const Vec3 blade = Rotate(pose.sword.rotation, {0.0f, 0.0f, 1.0f});
    const float reach = VisibleBladeReach(boss, body);
    const Vec3 front = Forward(state.yaw);
    const Vec3 across = VectorMath::FlatLeft(front);
    const Vec3 wallCenter = Add(state.origin, Mul(front, shift->shiftWallDistance));
    FireWall(world, object, boss, *shift, wallCenter, across, dt);
    SlashBlast(world, object, boss, body, *shift, dt, grip, blade, reach, wallCenter, across);
}

bool BossPhaseShiftVisuals::HoldTongues(const BossPhaseShift* shift) {
    return shift != nullptr && shift->state.skipFrame;
}

void BossPhaseShiftVisuals::Stop(HIKARI::WorldView& world, BossPhaseShift* shift) {
    if (shift != nullptr) {
        BossVfx::StopHandle(world, shift->state.ringVfx);
        BossVfx::StopHandle(world, shift->state.igniteVfx);
        BossVfx::StopHandle(world, shift->state.fistVfx);
        BossVfx::StopHandle(world, shift->state.flareVfx);
    }
}

} // namespace Project_TD2_2
