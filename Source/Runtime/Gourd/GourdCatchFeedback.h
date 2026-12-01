#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"
#include "GourdComponent.h"

namespace Project_TD2_2::GourdCatchFeedback {

// 捕まえた時と、口に入り切った時の手応えを、描画フレームでこの順に出す。
void Update(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::GourdCatchFeedback
