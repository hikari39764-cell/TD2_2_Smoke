#pragma once

#include "BossHud.h"
#include "HudInput.h"

namespace Project_TD2_2::BossHudDraw {

// 1 フレーム進めて、ボスの HP の条と、続けて当てた分の数字を描く（出ていない間も値の動きは進める）。
void Draw(BossHud& hud, const HudInput& input);

} // namespace Project_TD2_2::BossHudDraw
