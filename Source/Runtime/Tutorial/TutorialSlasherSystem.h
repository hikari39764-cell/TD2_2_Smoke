#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::TutorialSlasherSystem {

// 固定 tick（課題の流れが撃つかを決めた後、プレイヤーの前）：撃つ間は間を置いて斬撃を出し、飛ばし、当たり・回避・
// 吸い込みを判じる。当たればプレイヤーへダメージ、吸われればひょうたんへ煙を足す。
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
// 描画のフレーム：斬撃のエフェクトを出し、置き場所と入力を送り、消えた斬撃のエフェクトを止める。
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::TutorialSlasherSystem
