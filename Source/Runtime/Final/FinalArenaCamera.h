#pragma once

#include "../Player/Player.h"
#include "FinalPhaseComponent.h"
#include "SerpentComponent.h"

namespace Project_TD2_2 {

// 第 3 段階の島の上の戦いのゲームのカメラ：大蛇の頭をロックした時の見せ方（水平の距離で 3 段。真上を通る間は向きを
// 止め、縁の下に隠れたら追わない。噛みつきの予備で少し引く）と、ロックしていない時に画面の外で技をためた時の振り向け。
// プレイヤーの PlayerGiantLock を毎 tick 入れ直す（カメラの側が読む）。値は FinalPhase の「島の上の戦いのカメラ」。
namespace FinalArenaCamera {

// 1 tick。serpent が島の上の戦いの大蛇（HP が残っている）なら見せ方を入れ、nullptr なら外す。
void Step(const FinalPhase* final, FinalArenaCameraState* state, const Serpent* serpent, Player& player,
          uint64_t tick);

} // namespace FinalArenaCamera
} // namespace Project_TD2_2
