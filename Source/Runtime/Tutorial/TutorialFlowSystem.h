#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::TutorialFlowSystem {

// 固定 tick（練習の的が当たりを数えた後）：いまの課題の量を数え、できたら次の課題へ進める。全部終わると壁を開ける。
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::TutorialFlowSystem
