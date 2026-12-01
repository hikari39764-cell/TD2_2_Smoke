#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::BurnFieldSystem {

// 斬撃がその tick に塗った火を判定するため、ボスの更新の後に動く。
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::BurnFieldSystem
