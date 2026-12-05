#pragma once

#include "HIKARI/Project/WorldView.h"
#include "SerpentComponent.h"
#include "SerpentPlayerView.h"

namespace Project_TD2_2 {

// 追跡戦の 1 tick：大蛇の頭の動き・攻撃と、プレイヤーの側の決まり（筋斗雲はふだんどおり自由に飛ぶ。離れすぎる所に
// 空気の壁・被弾で少し遅れる・乗ったまま吸える）。大蛇は、逃げる速さの上限までで、プレイヤーとの距離を保って逃げる。
// 上限と保つ距離は、追う段の間に時間で下がり、霧の塊を吸うとさらに下がる（腕に寄らず、決まった長さで追い付ける）。
// 追う段が長引けば、大蛇の方からプレイヤーへ来る。頭に届けば勝ち。
// 段は、始め（プレイヤーが雲で付いて来るのを、決めた秒まで待つ）→ 追う → 頭に追い付いた（勝ち）。
namespace SerpentChaseRules {

// 場面のプレイヤー（体・筋斗雲・ひょうたん）の、この tick の見え方。プレイヤーがいなければ player が nullptr。
// 速度は前の tick の位置から測る（serpent に覚える）。部品の指す先はこの tick の中だけで使う。
SerpentPlayerView CollectPlayer(HIKARI::WorldView& world, Serpent& serpent, float dt);
// 追跡戦を始める（輪・攻撃・霧の途中を作り直す）。
void Begin(Serpent& serpent, const SerpentPlayerView& view);
// 追跡戦の 1 tick。
void Step(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick);
// 雲に乗って大蛇へ付いて来ているか（頭までの距離が、大蛇の保つ距離より chaseFollowSlack 以上は離れていない）。
bool Following(const Serpent& serpent, const SerpentPlayerView& view);
// 頭に追い付いてからの秒（まだなら負）。
float CaughtSeconds(const Serpent& serpent);
// 追い上げの割合（0 が追い始め、1 が大蛇が疲れ切った所）。
float Progress(const Serpent& serpent);

} // namespace SerpentChaseRules
} // namespace Project_TD2_2
