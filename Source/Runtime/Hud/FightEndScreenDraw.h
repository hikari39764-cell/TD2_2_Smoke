#pragma once

#include "HIKARI/Project/WorldView.h"
#include "FightEndScreen.h"
#include "HudInput.h"

namespace Project_TD2_2::FightEndScreenDraw {

// 1 フレーム進めて、決着の画面（負け・勝ち）と、やり直す前後の覆いを描く。object は画面の物体（勝ちの霧の送り主）。
void Draw(HIKARI::WorldView& world, HIKARI::ObjectView object, FightEndScreen& screen, const HudInput& input);

} // namespace Project_TD2_2::FightEndScreenDraw
