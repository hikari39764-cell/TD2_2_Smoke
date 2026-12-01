#pragma once

#include "HIKARI/Project/SequenceView.h"
#include "HIKARI/Project/WorldView.h"
#include "BossComponent.h"

namespace Project_TD2_2::BossShowPlayback {

// 演出（登場・フェーズの変わり目）が演出の資産（Sequence）を流す時の、2 つの演出に共通の決まり事。

// プレイヤーがこれより近い時は、向きが決まらないので向きを変えない (m)。
inline constexpr float kFaceMinDistance = 0.5f;

// 資産を流す速さの倍率を、流せる幅に収める。
float ClampRate(float rate);

// 資産を流す設定（速さの倍率・優先度）。最後まで流れても最後のカメラの姿勢のまま待たせる：待たせないと、流れ終わった
// フレームから次の段へ入る tick までの間、カメラがゲームのカメラへ一度切り替わってしまう。
HIKARI::GameProjectSequencePlayOptions PlayOptions(float playbackRate);

// 演技の長さの上限 (tick)。流れ終わったのを見落としても、資産の長さからこの秒を過ぎたら演技を終える（時間の停止・スロー
// の分の余り）。playbackRate は ClampRate を通した値。
int ShowTicks(float durationSeconds, float playbackRate);

// 流れ終わった、または終わりの少し手前に着いた。終わりまで流すと最後のカットが切れたフレームにカメラがゲームの
// カメラへ一度切り替わるので、次の段へ入って資産を止める。
bool ReachedEnd(const HIKARI::GameProjectSequencePlaybackSnapshot& snapshot);

// 流している資産を止める（流れ終わった・流していない時は何もしない）。
void Stop(HIKARI::WorldView& world, HIKARI::GameProjectSequencePlaybackHandle handle);

// 体の物体を舞台に止めておく間の変換（舞台の足元から体の高さの半分だけ上。向きは舞台の向き）。
HIKARI::GameProjectTransform StageTransform(const Boss& boss, HIKARI::GameProjectFloat3 origin, float yaw);

} // namespace Project_TD2_2::BossShowPlayback
