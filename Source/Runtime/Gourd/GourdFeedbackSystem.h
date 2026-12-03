#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::GourdFeedbackSystem {

// 発射の手応え（カメラ・色ずれ・振動・火弾の合図）と、吸い取りの手応えを、描画フレームの最後に出す。
// 呼ぶ順は GameLoop.cpp の表に従う。
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::GourdFeedbackSystem
