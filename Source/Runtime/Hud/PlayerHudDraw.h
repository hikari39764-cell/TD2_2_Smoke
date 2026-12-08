#pragma once

#include "HudInput.h"
#include "PlayerHud.h"

namespace Project_TD2_2::PlayerHudDraw {

// 1 フレーム進めて、プレイヤーの HUD を描く（出ていない間も値の動きは進める）。
void Draw(PlayerHud& hud, const HudInput& input);

// ヒョウタンの側（GourdHudDraw.cpp）。Step は値の動き、Draw は描くだけ。alpha は全体の不透明度、slide は左へずらす px。
void StepGourd(PlayerHud& hud, const HudInput& input);
void DrawGourd(const PlayerHud& hud, const HudInput& input, float alpha, float slide);

} // namespace Project_TD2_2::PlayerHudDraw
