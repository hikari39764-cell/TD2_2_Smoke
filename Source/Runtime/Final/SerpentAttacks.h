#pragma once

#include "SerpentComponent.h"
#include "SerpentPlayerView.h"

namespace Project_TD2_2 {

// 追跡戦の大蛇の攻撃：雷（予兆の後にプレイヤーの行く先へ落ちる。一発か三連）と霧の塊（吸えば霧が増え、吸わずに
// 当たれば小さな痛手）。どちらも雲からは落とさない。間合いと選び方は SerpentComponent の項目。
namespace SerpentAttacks {

// 攻撃の途中を消す（追跡戦の始め）。出ている雷と霧の塊も消す。
void Reset(Serpent& serpent);
// 1 tick：出ている雷と霧の塊を進め、間合いが来ていれば次の攻撃を出す。
void Step(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick);

} // namespace SerpentAttacks
} // namespace Project_TD2_2
