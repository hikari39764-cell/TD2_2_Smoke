#pragma once

#include "HIKARI/Project/WorldView.h"
#include "HudInput.h"

namespace Project_TD2_2::CombatHud {

// 場面に置いた戦いの HUD（PlayerHud・BossNameCard・BossHud・FightEndScreen。それぞれ最初の 1 つ）を 1 フレーム進めて、プレイヤー、
// ボスの名前、ボス、決着の画面の順に重ねて描く。置いていない物は描かない。見本（HudPreview）の番号が 0 でなければ、actual の代わりに
// 見本の値で描く。
void Draw(HIKARI::WorldView& world, const HudInput& actual);

} // namespace Project_TD2_2::CombatHud
