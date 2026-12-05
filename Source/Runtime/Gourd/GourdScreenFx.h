#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"
#include "GourdComponent.h"

namespace Project_TD2_2::GourdScreenFx {

// 吸い込みの全画面の効果（AbsorbLens）を、描画フレームごとに決めて送る。口の位置と吸い込みの寄り（absorbBlend・
// pullBlend）が決まった後（GourdSystem の LateUpdate の後）に呼ぶ。
void Update(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::GourdScreenFx
