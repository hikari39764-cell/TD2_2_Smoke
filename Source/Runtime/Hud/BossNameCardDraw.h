#pragma once

#include "BossNameCard.h"
#include "HudInput.h"

namespace Project_TD2_2::BossNameCardDraw {

// 1 フレーム進めて、ボスの名前を描く。名前が出ている（消えていく間も含む）なら true を返す（その間はボスの条を出さない）。
bool Draw(BossNameCard& card, const HudInput& input);

} // namespace Project_TD2_2::BossNameCardDraw
