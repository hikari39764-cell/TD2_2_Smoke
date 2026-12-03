#pragma once

#include <algorithm>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraViewSnapshot.h"
#include "HIKARI/Project/SequenceView.h"
#include "HIKARI/Project/WorldView.h"
#include "../Boss/BossFrame.h"
#include "../Common/FixedTick.h"

// 登場（BossIntroVisuals・BossIntroEffects）とフェーズの変わり目の演出（BossPhaseShiftVisuals）が、同じやり方で
// 演出の資産（Sequence）に付いて行くための共通の道具。State は、それぞれの演出の状態（sequence・sequenceSeen・
// sequenceStall・sequenceStalled・showSeconds・filmValid・filmEye・filmTarget・filmFov を持つもの）。
namespace Project_TD2_2::BossCinematicShared {

// 流れているはずの演出の資産の時刻が、ゲームの時間でこれだけ進まなければ、自分の時計に切り替える (秒)。
inline constexpr float kSequenceStallSeconds = 0.25f;

// 演技の時計 showSeconds を、演出の資産の時刻に合わせる。合わせた（か、一時停止を待っている）なら true、流れ終わった・
// 止まったまま進まない時は false（呼ぶ側が自分の時計をゲームの時間で進める）。資産は受け付けられても、演出の機能が
// 切ってあると時刻が進まないので、流れているのに kSequenceStallSeconds の間進まなければ、それからは自分の時計で流す
// （stalledWarning を 1 度だけ記録に書く）。
// 資産は、このフレームの systems の後に、このフレームのゲームの時間だけ進み、カメラもその時刻で決まる。読める時刻より
// 1 歩（dt × rate）先で演技を進める：役者の姿とカットの切り替わりが同じフレームに来る（1 フレーム遅れると、クリップが
// 替わるカットの最初のフレームに、前のクリップの最後の姿が写る）。
template <typename State>
bool FollowSequence(HIKARI::WorldView& world, State& state, float dt, float rate, const char* stalledWarning) {
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    if (state.sequenceStalled || !state.sequence.IsValid() ||
        !world.GetSequence().GetSnapshot(state.sequence, snapshot))
        return false;
    if (snapshot.state == HIKARI::GameProjectSequencePlaybackState::Paused)
        return true;
    if (snapshot.state != HIKARI::GameProjectSequencePlaybackState::Playing)
        return false;
    if (snapshot.timeSeconds != state.sequenceSeen) {
        state.sequenceSeen = snapshot.timeSeconds;
        state.sequenceStall = 0.0f;
        state.showSeconds = snapshot.timeSeconds + dt * rate;
        return true;
    }
    state.sequenceStall += dt;
    if (state.sequenceStall < kSequenceStallSeconds)
        return true;
    state.sequenceStalled = true;
    BossLog::Warn(stalledWarning);
    return false;
}

// ゲームのカメラへ滑らかに戻すため、演出の資産を再生している間だけ描画カメラを控える。
// 資産が止まった後はすでにゲームのカメラに切り替わることがあり、渡しの起点には使えない。
template <typename State>
void KeepFilmPose(HIKARI::WorldView& world, State& state, bool showing) {
    HIKARI::GameProjectCameraPose film{};
    HIKARI::GameProjectSequencePlaybackSnapshot playback{};
    if (showing && world.GetSequence().GetSnapshot(state.sequence, playback) &&
        playback.state == HIKARI::GameProjectSequencePlaybackState::Playing &&
        world.GetCamera().GetRenderedPose(film) && film.verticalFovRadians > 0.0f) {
        state.filmValid = true;
        state.filmEye = film.eye;
        state.filmTarget = film.target;
        state.filmFov = film.verticalFovRadians;
    }
}

// 登場の一息の段の進み（0〜1）：段に入ってからの固定 tick の数 frame のうち、seconds 秒で渡し切る。
inline float SettleByTicks(int frame, float seconds) {
    return std::clamp(static_cast<float>(frame) / std::max(1.0f, seconds * FixedTick::kPerSecond), 0.0f, 1.0f);
}

// 変わり目の演出の渡しの段の進み（0〜1）：段に入ってからの秒 elapsed のうち、seconds 秒で渡し切る。
inline float SettleBySeconds(float elapsed, float seconds) {
    return std::clamp(elapsed / std::max(0.01f, seconds), 0.0f, 1.0f);
}

} // namespace Project_TD2_2::BossCinematicShared
