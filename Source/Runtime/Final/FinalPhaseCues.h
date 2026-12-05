#pragma once

#include "../Boss/BossFrame.h"
#include "FinalPhaseComponent.h"

// 第 3 段階の入りの演出の、拍ごとの規則（見た目だけの弾・落下・体を隠す・大蛇・筋斗雲）。拍の順に 1 度ずつ呼ぶ。
namespace Project_TD2_2::FinalPhaseCues {

// 拍 cue の規則を済ませる。済ませたら true。プレイヤーを雲に乗せられない状態だった時だけ false（次の tick にまた
// 試す）。
bool Act(BossFrame& frame, FinalPhase& final, FinalCue cue);

} // namespace Project_TD2_2::FinalPhaseCues
