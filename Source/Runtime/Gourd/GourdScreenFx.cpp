#include "GourdScreenFx.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraViewSnapshot.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2::GourdScreenFx {
namespace {

// 効果の送り手の番号と優先度。全画面の効果（Action Post）は、優先度のいちばん高い 1 つしか掛からない：速度感（0）より
// 上、ボスの演出の白黒の閃き（10）より下にする。
constexpr uint64_t kSource = 0x5444324707ull;
constexpr int32_t kPriority = 5;
// これより弱ければ送らない（送らないフレームは効果が無く、ほかの効果へ譲る）。
constexpr float kFloor = 0.004f;
// 毎フレーム送る値の置き場所（AbsorbLens.hposteffect の params と同じ）。
// kFrameSlot：x 寄り、y 一拍、z・w 口の UV。kPulseSlot：x 輪の半径、y 輪の強さ、z 息づかいの波。
constexpr uint32_t kFrameSlot = 8u;
constexpr uint32_t kFrameMask = 15u;
constexpr uint32_t kPulseSlot = 9u;
constexpr uint32_t kPulseMask = 7u;
// 口の UV を収める範囲（画面の外も取る。効果資産の項目の範囲と同じ）。
constexpr float kUvMinimum = -2.0f;
constexpr float kUvMaximum = 3.0f;
// 輪が現れる時に強さを立ち上げる割合（輪が口へ着くまでを 1 として。始めの半径に、いきなり濃い輪を出さない）。
constexpr float kRingFadeInShare = 0.2f;

// このフレームの一拍：寄りの強さと、すぼまる輪の半径（画面の高さを 1）・強さ。
struct Pulse {
    float strength = 0.0f;
    float ringRadius = 0.0f;
    float ringStrength = 0.0f;
};

// 口を、場面の描画範囲の中の UV へ写す。カメラの前に無い・写せない時は false（u・v は変えない）。
bool ProjectMouth(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 mouth, float& u, float& v) {
    HIKARI::GameProjectCameraViewSnapshot snapshot{};
    HIKARI::GameProjectWorldToScreenResult result{};
    if (!world.GetCamera().TryGetViewSnapshot(snapshot) ||
        !HIKARI::ProjectWorldToScreen(snapshot, mouth, HIKARI::GameProjectScreenCoordinateSpace::PhysicalOutputPixels,
                                      result))
        return false;
    const uint32_t inFront = HIKARI::GameProjectWorldToScreenFlags(HIKARI::GameProjectWorldToScreenFlag::InFront);
    const auto& rect = snapshot.sceneContentPhysical;
    const float width = rect.right - rect.left;
    const float height = rect.bottom - rect.top;
    if ((result.flags & inFront) == 0u || width <= 0.0f || height <= 0.0f)
        return false;
    u = std::clamp((result.x - rect.left) / width, kUvMinimum, kUvMaximum);
    v = std::clamp((result.y - rect.top) / height, kUvMinimum, kUvMaximum);
    return true;
}

// 一拍の長さ（秒）。
float PulseLength(const Gourd& gourd) { return std::max(0.01f, gourd.screenGulpSeconds); }

// 一拍の、いまの強さ（始めが最大で、2 次で引く）。出していなければ 0。
float PulseStrength(const Gourd& gourd) {
    if (gourd.screenPulseAge < 0.0f)
        return 0.0f;
    const float left = 1.0f - VectorMath::Clamp01(gourd.screenPulseAge / PulseLength(gourd));
    return gourd.screenPulseScale * left * left;
}

// 輪が口へ着くまでの秒（一拍の始めの screenGulpRingShare の間）。
float RingSeconds(const Gourd& gourd) { return std::max(0.01f, PulseLength(gourd) * gourd.screenGulpRingShare); }

// 呑み込みの輪が、まだ口へ向かってすぼまっている途中か。
bool RingInFlight(const Gourd& gourd) {
    return gourd.screenPulseRing && gourd.screenPulseAge >= 0.0f && gourd.screenPulseAge < RingSeconds(gourd);
}

void StartPulse(Gourd& gourd, float scale, bool ring) {
    gourd.screenPulseAge = 0.0f;
    gourd.screenPulseScale = scale;
    gourd.screenPulseRing = ring;
    GameLog::InfoBounded<128>("GourdFeedback", "ScreenPulse tick=%llu ring=%d scale=%.3f",
                              static_cast<unsigned long long>(gourd.processedTick), static_cast<int>(ring),
                              static_cast<double>(scale));
}

// 噛んだ・呑み込んだ数が増えたら一拍を始め、出ている一拍を dt 秒（実時間）進めて、このフレームの値を返す。
Pulse StepPulse(Gourd& gourd, float dt) {
    if (gourd.screenBiteObserved != gourd.biteCount) {
        gourd.screenBiteObserved = gourd.biteCount;
        // 噛む：輪を出さない小さな一拍。出ている一拍より弱い時と、呑み込みの輪がまだ口へ着いていない間は割り込まない
        // （続けて捕まえた時に、呑み込みの一拍を切らない・すぼまる途中の輪を消さない）。
        if (!RingInFlight(gourd) && gourd.screenBiteShare > PulseStrength(gourd))
            StartPulse(gourd, gourd.screenBiteShare, false);
    }
    if (gourd.screenCatchObserved != gourd.catchCount) {
        gourd.screenCatchObserved = gourd.catchCount;
        StartPulse(gourd, gourd.catchSmall ? gourd.catchSmallScale : 1.0f, true);
    }
    Pulse pulse{};
    if (gourd.screenPulseAge < 0.0f)
        return pulse;
    if (gourd.screenPulseAge >= PulseLength(gourd)) {
        gourd.screenPulseAge = -1.0f;
        return pulse;
    }
    pulse.strength = PulseStrength(gourd);
    if (gourd.screenPulseRing) {
        // 輪は、一拍の始めの screenGulpRingShare の間に、始めの半径から口へ、加速しながらすぼまる（引き込みと同じく、
        // 初めゆっくり・終わり速く）。口へ着いたら消す。
        const float t = gourd.screenPulseAge / RingSeconds(gourd);
        if (t < 1.0f) {
            pulse.ringRadius = gourd.screenGulpStartRadius * (1.0f - t * t);
            pulse.ringStrength = gourd.screenPulseScale * VectorMath::Smoothstep(t / kRingFadeInShare);
        }
    }
    gourd.screenPulseAge += dt;
    return pulse;
}

// 出さない間：寄りと一拍を捨て、その間に増えた数も見たことにする（後からまとめて一拍を出さない）。
void Reset(Gourd& gourd) {
    gourd.screenHold = 0.0f;
    gourd.screenCatchObserved = gourd.catchCount;
    gourd.screenBiteObserved = gourd.biteCount;
    gourd.screenPulseAge = -1.0f;
    gourd.screenFxShown = false;
}

} // namespace

void Update(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, const HIKARI::FrameContext& frame) {
    const float amount = std::max(0.0f, gourd.screenFxAmount);
    // 筋斗雲に乗って吸える間（第 3 段階の追跡戦）は出さない：全画面の効果は 1 つしか掛からず、こちらを送ると、速度感の
    // 効果が丸ごと消える。
    if (!gourd.screenFxProfile.IsSet() || !(amount > 0.0f) || gourd.rideAbsorbTicks > 0) {
        Reset(gourd);
        return;
    }
    // 実時間で進める（噛む・呑み込む瞬間の止めの間も、寄りと輪は動き続ける）。
    const float dt = std::max(0.0f, frame.unscaledDt);
    const Pulse pulse = StepPulse(gourd, dt);
    // 欲しい寄り：斬撃を引き込んでいる間、入り切る直前へ向けて強める（呑み込みの一拍へつなぐ）。霧を吸っているだけの間は
    // screenAbsorbShare の分だけ（既定は 0＝出さない。満杯で吸えない間は 0 のまま）。
    const float absorb = VectorMath::Smoothstep(gourd.absorbBlend) * std::max(0.0f, gourd.screenAbsorbShare);
    const float wanted = absorb + gourd.screenPullShare * gourd.pullBlend * gourd.pullBlend;
    if (!(wanted > 0.0f) && !(gourd.screenHold > 0.0f) && !(pulse.strength > 0.0f)) {
        gourd.screenFxShown = false;
        return;
    }
    // 口がカメラの後ろにある・写せない間は、寄りを最後に写せた所のまま引いて消し、一拍は出さない（決め打ちの所へ
    // 寄せない）。
    const bool seen = ProjectMouth(world, gourd.drawMouthPosition, gourd.screenMouthU, gourd.screenMouthV);
    const float target = seen ? wanted : 0.0f;
    const float step =
        dt / std::max(0.01f, target > gourd.screenHold ? gourd.screenFxInSeconds : gourd.screenFxOutSeconds);
    gourd.screenHold += std::clamp(target - gourd.screenHold, -step, step);
    const float hold = gourd.screenHold * amount;
    const float gulp = seen ? pulse.strength * amount : 0.0f;
    if (hold <= kFloor && gulp <= kFloor) {
        gourd.screenFxShown = false;
        return;
    }
    HIKARI::GameProjectActionPostFrameRequest request{};
    request.sourceId = kSource ^ object.GetHandle().value;
    request.priority = kPriority;
    request.values[kFrameSlot] = {hold, gulp, gourd.screenMouthU, gourd.screenMouthV};
    request.channelMasks[kFrameSlot] = kFrameMask;
    // 息づかい：霧を口へ運ぶ脈（GourdAbsorbField の扇。同じ時計と速さ）に合わせて、寄りをわずかに強弱させる。
    const float breath = absorb * std::sin(VectorMath::kTau * gourd.gatherPulseFrequency * gourd.absorbSeconds);
    request.values[kPulseSlot] = {pulse.ringRadius, seen ? pulse.ringStrength * amount : 0.0f, breath, 0.0f};
    request.channelMasks[kPulseSlot] = kPulseMask;
    const bool accepted =
        world.GetPresentationVfx().SubmitActionPostProfile(std::string_view(gourd.screenFxProfile.guid), request);
    if (accepted && !gourd.screenFxShown)
        GameLog::InfoBounded<160>("GourdFeedback", "ScreenFxStart tick=%llu hold=%.3f gulp=%.3f mouthUv=(%.3f,%.3f)",
                                  static_cast<unsigned long long>(gourd.processedTick), static_cast<double>(hold),
                                  static_cast<double>(gulp), static_cast<double>(gourd.screenMouthU),
                                  static_cast<double>(gourd.screenMouthV));
    gourd.screenFxShown = accepted;
}

} // namespace Project_TD2_2::GourdScreenFx
