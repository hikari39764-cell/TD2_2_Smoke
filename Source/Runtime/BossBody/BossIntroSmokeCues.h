#pragma once

#include <algorithm>
#include <cstddef>

#include "BossBodyMath.h"
#include "../Boss/BossIntroComponent.h"

// 登場の煙が、効果の拍（演出の資産のイベント区間。BossIntroCue）の進み具合を調べる道具。
namespace Project_TD2_2::BossIntroSmokeCues {

using Kind = BossIntroCueKind;

// 流れている拍 kind の「段の中の秒」（流れていなければ負）と、その段の長さ。
inline float CueLocal(const BossIntroState& state, Kind kind, float& duration) {
    for (int k = 0; k < state.cueCount; ++k) {
        const BossIntroCue& cue = state.cues[static_cast<size_t>(k)];
        if (cue.kind != kind || !cue.entered || cue.left)
            continue;
        duration = std::max(BossBodyMath::kTiny, cue.clip.durationSeconds);
        return std::max(0.0f, state.showSeconds - cue.clip.startSeconds);
    }
    return -1.0f;
}

// 拍 kind が始まってからの秒（まだ始まっていなければ負。流れ終わった後も数える）。
inline float Since(const BossIntroState& state, Kind kind) {
    for (int k = 0; k < state.cueCount; ++k) {
        const BossIntroCue& cue = state.cues[static_cast<size_t>(k)];
        if (cue.kind == kind && cue.entered)
            return state.showSeconds - cue.clip.startSeconds;
    }
    return -1.0f;
}

// 拍 kind がもう流れ終わったか。
inline bool Passed(const BossIntroState& state, Kind kind) {
    for (int k = 0; k < state.cueCount; ++k)
        if (state.cues[static_cast<size_t>(k)].kind == kind && state.cues[static_cast<size_t>(k)].left)
            return true;
    return false;
}

// 演出の資産に、拍 kind の段があるか（流れたかどうかは問わない）。
inline bool Has(const BossIntroState& state, Kind kind) {
    for (int k = 0; k < state.cueCount; ++k)
        if (state.cues[static_cast<size_t>(k)].kind == kind)
            return true;
    return false;
}

// 煙が出始めに速く動く曲線。掛け算の順序も拍の計算でそろえる。
inline float FillCurve(float x) {
    const float t = std::clamp(x, 0.0f, 1.0f);
    return t * (2.0f - t);
}

// 点 at の真下の、舞台の地面の高さの点。
inline BossMath::Vec3 Ground(const BossIntroState& state, BossMath::Vec3 at) { return {at.x, state.origin.y, at.z}; }

} // namespace Project_TD2_2::BossIntroSmokeCues
