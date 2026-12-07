#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::TutorialFlowSystem {

// 固定 tick（練習の的が当たりを数えた後）：いまの課題の量を数え、できたら次の課題へ進める。全部終わると壁を開ける。
// 練習の斬撃を撃たせるかを決める（同じ tick の後で練習の斬撃が撃つ）。
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
// 描画のフレーム：土の場の煙を出しておき、全部終わってプレイヤーが離れたら止める。デバッグで飛ばす入力
// （既定は Shift を押しながら P）を読み、次の固定 tick で課題を全部終えたことにする。
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::TutorialFlowSystem
