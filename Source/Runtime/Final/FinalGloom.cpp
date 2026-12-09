#include "FinalGloom.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/EnvironmentView.h"
#include "HIKARI/Project/LocalFogView.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2 {
namespace {

using Float3 = HIKARI::GameProjectFloat3;

// 霞の箱の番号（同じ物体の中で別の箱）。
constexpr uint64_t kHazeInstance = 31u;
constexpr uint64_t kPallInstance = 32u;
// 進みがこれだけ変わるまで色調整を送り直さない（送るたびにエンジンが色調整の表を焼き直す）。
constexpr float kSendStep = 0.01f;
// 置き換えた色調整が、ほかから書き換えられたと見なすずれ。
constexpr float kGradingTolerance = 1.0e-3f;

Float3 ToFloat3(const HIKARI::Vec3& v) { return {v.x, v.y, v.z}; }

Float3 Tint(Float3 base, Float3 tint, float t) {
    return {base.x * VectorMath::Lerp(1.0f, tint.x, t), base.y * VectorMath::Lerp(1.0f, tint.y, t),
            base.z * VectorMath::Lerp(1.0f, tint.z, t)};
}

bool Same(Float3 a, Float3 b) {
    return std::fabs(a.x - b.x) < kGradingTolerance && std::fabs(a.y - b.y) < kGradingTolerance &&
           std::fabs(a.z - b.z) < kGradingTolerance;
}

// 暗くする段か：入りの演出で大蛇がにらんだ拍（Final.Glare）から・戦いへ渡る所・戦い・逃げる所（続きの演出に入ったら
// 戻す）。にらむ間に暗さを入れ始め、演出の資産の嵐の色調が抜けるのと入れ替える（渡しで色が跳ばない）。
bool Wanted(const FinalPhase& final) {
    const FinalPhaseState& state = final.state;
    if (!final.finalGloomEnabled || !final.finalGroundFight)
        return false;
    const bool glared = state.acted[static_cast<size_t>(FinalCue::Glare)];
    return state.beat == FinalBeat::Fight || state.beat == FinalBeat::Flee ||
           ((state.beat == FinalBeat::Settle || (state.beat == FinalBeat::Show && glared)) && !state.outro);
}

// 場の色：場面の色調整（置き換える前に覚えた値）に、暗さの倍率を進みの分だけ掛けて置き換える。ほかの見た目（フェーズ 2
// の場の色の戻り）が置き換えを書き換えたら、送り直す。進みが 0 に戻ったら覚えた値へ戻す。
void UpdateGrade(HIKARI::WorldView& world, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    const HIKARI::EnvironmentView environment = world.GetEnvironment();
    const float gloom = state.gloom;
    if (gloom <= 0.0f) {
        // 解かずに、置き換える前の値へ戻す（その前にほかの見た目が置き換えていた場合も、その色を残す）。
        if (state.gloomSent >= 0.0f && state.gloomBaseSeen)
            (void)environment.SetColorGradingOverride(state.gloomBase);
        state.gloomSent = -1.0f;
        state.gloomBaseSeen = false;
        return;
    }
    HIKARI::GameProjectColorGrading current{};
    const bool read = environment.GetColorGrading(current).Succeeded();
    const bool kept = read && state.gloomSent >= 0.0f && Same(current.shadowsTint, state.gloomGrading.shadowsTint) &&
                      Same(current.midtonesTint, state.gloomGrading.midtonesTint) &&
                      Same(current.highlightsTint, state.gloomGrading.highlightsTint);
    if (kept && std::fabs(gloom - state.gloomSent) < kSendStep && (gloom < 1.0f || state.gloomSent >= 1.0f))
        return;
    if (!state.gloomBaseSeen) {
        if (!read)
            return;
        state.gloomBase = current;
        state.gloomBaseSeen = true;
    }
    HIKARI::GameProjectColorGrading grading = state.gloomBase;
    grading.shadowsTint = Tint(grading.shadowsTint, ToFloat3(final.finalGloomShadowsTint), gloom);
    grading.midtonesTint = Tint(grading.midtonesTint, ToFloat3(final.finalGloomMidtonesTint), gloom);
    grading.highlightsTint = Tint(grading.highlightsTint, ToFloat3(final.finalGloomHighlightsTint), gloom);
    if (environment.SetColorGradingOverride(grading).Succeeded()) {
        state.gloomSent = gloom;
        state.gloomGrading = grading;
    }
}

HIKARI::GameProjectLocalFogVolume Box(Float3 center, Float3 size, Float3 color, float density, float scattering,
                                      float edge, float noise, float noiseScale, Float3 drift) {
    HIKARI::GameProjectLocalFogVolume volume{};
    volume.worldTransform.position = center;
    volume.worldTransform.scale = size;
    volume.color = {std::clamp(color.x, 0.0f, 1.0f), std::clamp(color.y, 0.0f, 1.0f), std::clamp(color.z, 0.0f, 1.0f)};
    volume.density = std::clamp(density, 0.0f, 10.0f);
    volume.scatteringIntensity = std::clamp(scattering, 0.0f, 8.0f);
    volume.edgeFalloff = std::clamp(edge, 0.0f, 1.0f);
    volume.noiseStrength = std::clamp(noise, 0.0f, 1.0f);
    volume.noiseScale = std::clamp(noiseScale, 0.001f, 100.0f);
    volume.noiseOffset = drift;
    return volume;
}

} // namespace

void FinalGloom::Update(HIKARI::WorldView& world, FinalPhase& final, float dt) {
    FinalPhaseState& state = final.state;
    const float step = std::max(dt, 0.0f) / std::max(final.finalGloomSeconds, 0.05f);
    const float target = Wanted(final) ? 1.0f : 0.0f;
    // 演出を本当に飛ばした時は、飛ばした先の暗さへすぐ合わせる（資産の嵐の色調は飛ばした所で消えるので、寄せると
    // 明るく跳ねてから暗くなる）。
    if (state.gloomSnap) {
        state.gloomSnap = false;
        state.gloom = target;
    }
    state.gloom = state.gloom < target ? std::min(state.gloom + step, target) : std::max(state.gloom - step, target);
    if (state.gloom > 0.0f) {
        const Float3 wind = ToFloat3(final.finalHazeWind);
        // むらは風下へ流す（箱は動かさず、むらの読み出しを風上へずらす）。
        state.hazeDrift = {std::fmod(state.hazeDrift.x - wind.x * dt, 4096.0f),
                           std::fmod(state.hazeDrift.y - wind.y * dt, 4096.0f),
                           std::fmod(state.hazeDrift.z - wind.z * dt, 4096.0f)};
    }
    UpdateGrade(world, final);
    if (state.gloom >= 1.0f && !state.gloomFullLogged) {
        state.gloomFullLogged = true;
        GameLog::InfoBounded<160>("Final", "Gloom full sent=%.2f base=%d", state.gloomSent,
                                  state.gloomBaseSeen ? 1 : 0);
    } else if (state.gloom <= 0.0f) {
        state.gloomFullLogged = false;
    }
}

void FinalGloom::Render(HIKARI::WorldView& world, HIKARI::ObjectView owner, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    const HIKARI::LocalFogView fog = world.GetLocalFog();
    if (state.gloom <= 0.0f || !final.finalGloomFog) {
        (void)fog.Remove(owner.GetHandle(), kHazeInstance);
        (void)fog.Remove(owner.GetHandle(), kPallInstance);
        return;
    }
    // 出始め・消え際は濃さだけを変える（むらの形は変えない）。
    const float amount = VectorMath::Smoothstep(state.gloom);
    const Float3 center = ToFloat3(final.finalHazeCenter);
    const HIKARI::GameProjectWorldResult haze = fog.Submit(owner.GetHandle(), kHazeInstance,
                     Box(center, ToFloat3(final.finalHazeSize), ToFloat3(final.finalHazeColor),
                         final.finalHazeDensity * amount, final.finalHazeScattering, final.finalHazeEdge,
                         final.finalHazeNoise, final.finalHazeNoiseScale, state.hazeDrift));
    const Float3 pall = ToFloat3(final.finalPallSize);
    const HIKARI::GameProjectWorldResult cover = fog.Submit(owner.GetHandle(), kPallInstance,
                     Box({center.x, center.y + 0.5f * pall.y, center.z}, pall, ToFloat3(final.finalPallColor),
                         final.finalPallDensity * amount, final.finalHazeScattering, 0.35f, 0.3f,
                         final.finalHazeNoiseScale * 0.25f, Float3{state.hazeDrift.x * 0.5f, 0.0f,
                                                                    state.hazeDrift.z * 0.5f}));
    if ((!haze.Succeeded() || !cover.Succeeded()) && !state.gloomFogWarned) {
        state.gloomFogWarned = true;
        GameLog::WarnBounded<160>("Final", "島の霞の箱を出せません（霞 %d・覆い %d）", static_cast<int>(haze.code),
                                  static_cast<int>(cover.code));
    }
}

void FinalGloom::Stop(HIKARI::WorldView& world, HIKARI::ObjectView owner, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    if (state.gloomSent >= 0.0f)
        world.GetEnvironment().ClearColorGradingOverride();
    state.gloom = 0.0f;
    state.gloomSent = -1.0f;
    state.gloomBaseSeen = false;
    if (owner.IsValid()) {
        const HIKARI::LocalFogView fog = world.GetLocalFog();
        (void)fog.Remove(owner.GetHandle(), kHazeInstance);
        (void)fog.Remove(owner.GetHandle(), kPallInstance);
    }
}

} // namespace Project_TD2_2
