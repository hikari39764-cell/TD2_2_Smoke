#pragma once

#include "FinalPhaseComponent.h"

namespace Project_TD2_2 {

struct Player;

// 第 3 段階の入りの演出の後の、ゲームのカメラ（雲に乗ったカメラ）への渡し（変わり目の演出の BossPhaseShiftCamera と
// 同じやり方）。渡しの段の間、演出の資産が最後に見せていたカメラの姿勢から、ゲームのカメラへ滑らかに混ぜる重みを
// プレイヤーのカメラへ渡す。ゲームのカメラは state.focus（大蛇の頭）へ向けておく。
namespace FinalShowCamera {

// 演技と渡しの段の間、このフレームの姿勢をプレイヤーへ渡す（描画のフレームごと。FinalPhaseShow::Update の後）。
void Update(const FinalPhase& final, Player& player);

} // namespace FinalShowCamera
} // namespace Project_TD2_2
