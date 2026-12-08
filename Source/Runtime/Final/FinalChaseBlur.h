#pragma once

#include "HIKARI/Project/WorldView.h"
#include "FinalEndingComponent.h"

namespace Project_TD2_2 {

// 締めの演出の飛ぶ区間の「追い撮りのぶれ」（Action Post の ChaseBlur）。
// エンジンの動きのぼかしは、骨のある模型の画素を世界に止まっている物として流すので、カメラと一緒に飛ぶプレイヤーまで
// 背景と同じにぶれる。ここでは前のフレームと今のフレームのカメラから、深さで画素ごとの流れを出す着色器へ値を送り、
// プレイヤー（とひょうたん）の模型に分類の印を付けて、そこは流さない。強さは演出の資産の Chase:<強さ> の区間で決める。
namespace FinalChaseBlur {

// 描画のフレームごと（FinalEndingShow::Late）。amount は区間の強さ（0 で送らない。前のカメラは覚え続ける）、
// unscaledSeconds はこのフレームの実時間。
void Submit(HIKARI::WorldView& world, FinalEnding& ending, float amount, float unscaledSeconds);
// 演出が終わった・飛ばした時：模型の分類の印を外し、前のカメラを忘れる。
void Stop(FinalEnding& ending);

} // namespace FinalChaseBlur
} // namespace Project_TD2_2
