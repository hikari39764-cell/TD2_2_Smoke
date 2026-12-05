#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::TutorialTargetSystem {

// 固定 tick（プレイヤーのロックの入れ切りの後、プレイヤーと砲撃の前）：命中を数えて HP を満たし、揺らす。
// プレイヤーが近い間は、ロックオンと照準の相手をこの的にする。
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
// 描画のフレーム（カメラの前）：ロック中のカメラが見る高さを、この的の高さに戻す（ボスの側が毎 tick 自分の高さを
// 入れるため）。
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::TutorialTargetSystem
