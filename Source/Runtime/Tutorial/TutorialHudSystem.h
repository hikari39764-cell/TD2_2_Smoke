#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::TutorialHudSystem {

// 描画のフレーム：いまの課題の文と進みを、画面の左上の板に描く（立即式：毎フレーム描く）。
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::TutorialHudSystem
