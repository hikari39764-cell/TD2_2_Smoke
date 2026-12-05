#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::StageSystem {

// 固定 tick：通れない壁の当たりを、閉じていれば置いた位置へ、開いていれば届かない所へ動かす。
// 島の渡りは、プレイヤーが箱に入ったら渡り終えとし、後ろの壁を閉じて霧の時間を進める。
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
// 描く前：閉じている壁の霞と、渡り終えた後の霧を出す（どちらも毎フレーム出し、出さなければ消える）。
void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::StageSystem
