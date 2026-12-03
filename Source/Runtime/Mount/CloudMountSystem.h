#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::CloudMountSystem {

// 筋斗雲：入力を読み、乗る・降りるを切り替え、騎乗中の運動を運動学の移動として出す（規則は CloudMountRules）。
// プレイヤーの後に動く：PreFixedUpdate で乗る・降りるを決め、同じ tick の PlayerSystem の移動を止める／戻す。
void Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PreFixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::CloudMountSystem
