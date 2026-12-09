#include "FinalEndingShots.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include "HIKARI/Project/ProjectDataView.h"
#include "../Common/GameLog.h"
#include "../Common/ProjectDataText.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "FinalEndingStage.h"

namespace Project_TD2_2::FinalEndingShots {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using Quat = HIKARI::GameProjectQuaternion;

// 表の列：番号、時刻、舞台の空間の位置、終わり方、大きさ。
constexpr size_t kColumns = 7;
// 弾のエフェクトの入力：飛んでいる間 1、飛び終えたら 0（尾を出すのを止める）。
constexpr const char* kFlyInput = "input.fly";
// 向きを出す時の、前の位置との時刻の差 (秒)。
constexpr float kAimStep = 1.0f / 60.0f;

// 道筋の、時刻 seconds の位置（舞台の空間。端は端の点のまま）。
Vec3 LocalAt(const FinalEndingState& state, const FinalEndingShot& shot, float seconds) {
    const FinalEndingShotSample* samples = state.shotSamples.data() + shot.first;
    if (shot.count == 1 || seconds <= samples[0].t)
        return samples[0].position;
    if (seconds >= samples[shot.count - 1].t)
        return samples[shot.count - 1].position;
    const auto next = std::upper_bound(samples, samples + shot.count, seconds,
                                       [](float t, const FinalEndingShotSample& s) { return t < s.t; });
    const FinalEndingShotSample& b = *next;
    const FinalEndingShotSample& a = *(next - 1);
    return VectorMath::Lerp(a.position, b.position, (seconds - a.t) / std::max(b.t - a.t, 1e-6f));
}

Vec3 WorldAt(const FinalEndingState& state, const FinalEndingShot& shot, float seconds) {
    return FinalEndingStage::ToWorld(FinalEndingStage::StageAt(state, seconds), LocalAt(state, shot, seconds));
}

// +Z を forward へ向ける回転（上は世界の上のまま。真上・真下は横へ逃がす）。
Quat Facing(Vec3 forward) {
    const float flat = std::hypot(forward.x, forward.z);
    const float yaw = flat > 1e-5f ? std::atan2(forward.x, forward.z) : 0.0f;
    const float pitch = std::atan2(forward.y, std::max(flat, 1e-5f));
    const Quat aroundY{0.0f, std::sin(yaw * 0.5f), 0.0f, std::cos(yaw * 0.5f)};
    const Quat aroundX{std::sin(-pitch * 0.5f), 0.0f, 0.0f, std::cos(-pitch * 0.5f)};
    return VectorMath::Multiply(aroundY, aroundX);
}

void StopShot(HIKARI::WorldView& world, FinalEndingShot& shot) {
    if (shot.effect.IsValid())
        (void)world.GetVfx().Stop(shot.effect);
    shot.effect = {};
}

HIKARI::GameProjectTransform Placed(const FinalEnding& ending, const FinalEndingShot& shot, float seconds) {
    const FinalEndingState& state = ending.state;
    HIKARI::GameProjectTransform transform{};
    transform.position = WorldAt(state, shot, seconds);
    const Vec3 before = WorldAt(state, shot, seconds - kAimStep);
    const Vec3 after = WorldAt(state, shot, seconds + kAimStep);
    transform.rotation = Facing(VectorMath::Normalize(VectorMath::Difference(after, before), Vec3{0.0f, 0.0f, 1.0f}));
    const float scale = std::max(ending.endingShotScale * shot.size, 0.01f);
    transform.scale = {scale, scale, scale};
    return transform;
}

HIKARI::GameProjectVfxParameterOverrides Flying(bool flying) {
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kFlyInput, flying ? 1.0f : 0.0f);
    return parameters;
}

} // namespace

void Load(HIKARI::WorldView& world, FinalEnding& ending) {
    FinalEndingState& state = ending.state;
    state.shotSamples.clear();
    state.shots.clear();
    if (ending.endingShotsFile.empty())
        return;
    ProjectDataText::TextSink sink;
    world.GetProjectData().ReadText(ending.endingShotsFile, sink);
    if (!sink.ok) {
        GameLog::WarnBounded<256>("Boss", "[FinalEnding] 弾の表が読めません（Data/%s）。弾を出しません",
                                  ending.endingShotsFile.c_str());
        return;
    }
    const std::string& text = sink.text;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        float v[kColumns]{};
        if (ProjectDataText::ParseRow(std::string_view(text.data() + start, end - start), v, kColumns)) {
            const int id = static_cast<int>(std::lround(v[0]));
            // 同じ番号の行が続く間が 1 発。時刻は増えて行く行だけを使う。
            if (state.shots.empty() || state.shots.back().id != id) {
                FinalEndingShot shot;
                shot.id = id;
                shot.first = state.shotSamples.size();
                const int kind = static_cast<int>(std::lround(v[5]));
                shot.end = kind == 1   ? FinalEndingShotEnd::Burst
                           : kind == 2 ? FinalEndingShotEnd::BigBurst
                                       : FinalEndingShotEnd::Fade;
                shot.size = std::max(v[6], 0.01f);
                state.shots.push_back(shot);
            }
            FinalEndingShot& shot = state.shots.back();
            if (shot.count == 0 || v[1] > state.shotSamples.back().t) {
                state.shotSamples.push_back({v[1], Vec3{v[2], v[3], v[4]}});
                ++shot.count;
            }
        }
        start = end + 1;
    }
    GameLog::InfoBounded<200>("Boss", "EndingShots shots=%zu samples=%zu file=%s", state.shots.size(),
                              state.shotSamples.size(), ending.endingShotsFile.c_str());
}

void Reset(HIKARI::WorldView& world, FinalEnding& ending) {
    for (FinalEndingShot& shot : ending.state.shots) {
        StopShot(world, shot);
        shot.launched = shot.landed = shot.cleared = false;
        shot.landedAge = 0.0f;
    }
}

void Update(HIKARI::WorldView& world, FinalEnding& ending, float seconds, float dt, bool acting) {
    FinalEndingState& state = ending.state;
    if (state.shots.empty())
        return;
    if (!acting) {
        for (FinalEndingShot& shot : state.shots) {
            StopShot(world, shot);
            shot.cleared = shot.launched;
        }
        return;
    }
    if (!ending.endingShotEffect.IsSet())
        return;
    for (FinalEndingShot& shot : state.shots) {
        if (shot.cleared || shot.count == 0)
            continue;
        const float first = state.shotSamples[shot.first].t;
        const float last = state.shotSamples[shot.first + shot.count - 1].t;
        if (!shot.launched) {
            if (seconds < first)
                continue;
            shot.launched = true;
            // 始めから終わりを過ぎている（時刻が跳んだ）弾は出さない。
            if (seconds >= last) {
                shot.cleared = true;
                continue;
            }
            HIKARI::GameProjectVfxPlayRequest play{};
            play.asset = VfxPlayback::Reference(ending.endingShotEffect);
            play.transform = Placed(ending, shot, seconds);
            play.randomSeed = static_cast<uint32_t>(shot.id) * 2654435761u + 17u;
            play.parameters = Flying(true);
            shot.effect = world.GetVfx().Play(play);
            continue;
        }
        if (!shot.landed) {
            const bool arrived = seconds >= last;
            HIKARI::GameProjectVfxUpdateRequest update{};
            update.updateTransform = 1u;
            update.updateParameters = 1u;
            update.transform = Placed(ending, shot, std::min(seconds, last));
            update.parameters = Flying(!arrived);
            if (shot.effect.IsValid())
                (void)world.GetVfx().Update(shot.effect, update);
            if (!arrived)
                continue;
            shot.landed = true;
            shot.landedAge = 0.0f;
            if (shot.end != FinalEndingShotEnd::Fade && ending.endingShotBurstEffect.IsSet()) {
                const float scale = shot.end == FinalEndingShotEnd::BigBurst ? ending.endingShotBigBurstScale
                                                                           : ending.endingShotBurstScale;
                (void)VfxPlayback::PlayOneShot(world, ending.endingShotBurstEffect, update.transform.position,
                                               std::max(scale * shot.size, 0.01f));
            }
            continue;
        }
        // 尾の煙だけ残っている：決めた秒で片付ける。
        shot.landedAge += dt;
        if (shot.landedAge >= ending.endingShotTrailSeconds) {
            StopShot(world, shot);
            shot.cleared = true;
        }
    }
}

} // namespace Project_TD2_2::FinalEndingShots
