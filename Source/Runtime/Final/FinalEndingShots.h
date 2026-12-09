#pragma once

#include "HIKARI/Project/WorldView.h"
#include "FinalEndingComponent.h"

// 第 3 段階の締めの演出の弾（見た目だけ）：表（Data/Final/ending_shots.csv）の道筋を、火と煙の弾のエフェクトが飛ぶ。
// 道筋の点は舞台の空間で、その時刻の舞台で世界へ移す（舞台は進んで行くので、尾の煙は後ろへ流れて行く）。飛び終えた
// 弾は、弾ける（表の終わり方）か、そのまま消え、尾の煙だけがしばらく残る。当たりは無い。
namespace Project_TD2_2::FinalEndingShots {

// 表を読む（無い・空なら弾を出さないだけ）。
void Load(HIKARI::WorldView& world, FinalEnding& ending);
// 演出を始める時：出した印を全部消す（残っているエフェクトは止める）。
void Reset(HIKARI::WorldView& world, FinalEnding& ending);
// 描画のフレームごと：時刻 seconds（演出の資産の秒）の弾を置く。acting が偽（演技の外・飛ばした）なら全部止める。
void Update(HIKARI::WorldView& world, FinalEnding& ending, float seconds, float dt, bool acting);

} // namespace Project_TD2_2::FinalEndingShots
