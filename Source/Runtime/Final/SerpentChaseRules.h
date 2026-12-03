#pragma once

#include "HIKARI/Project/WorldView.h"
#include "SerpentComponent.h"
#include "SerpentPlayerView.h"

namespace Project_TD2_2 {

// 追跡戦の 1 tick：大蛇の頭の動き・攻撃と、プレイヤーの側の決まり（筋斗雲の霧の消費・尽きた後の猶予と降ろし・
// 霧が足りない間は呼べない・被弾の遅れ・乗ったまま吸える）。
namespace SerpentChaseRules {

// 場面のプレイヤー（体・筋斗雲・ひょうたん）の、この tick の見え方。プレイヤーがいなければ player が nullptr。
// 速度は前の tick の位置から測る（serpent に覚える）。部品の指す先はこの tick の中だけで使う。
SerpentPlayerView CollectPlayer(HIKARI::WorldView& world, Serpent& serpent, float dt);
// 追跡戦を始める（輪・攻撃・霧の途中を作り直す）。
void Begin(Serpent& serpent, const SerpentPlayerView& view);
// 追跡戦の 1 tick。
void Step(HIKARI::WorldView& world, Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick);

} // namespace SerpentChaseRules
} // namespace Project_TD2_2
