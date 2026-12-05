#pragma once

#include "SerpentComponent.h"
#include "SerpentPlayerView.h"

namespace Project_TD2_2 {

// 追跡戦の大蛇の道筋（島の周りの輪。SerpentChaseRuntime::loop）に沿った測り方。輪の上の所を「断面」として、プレイヤー
// の位置を、輪の始めからの長さと、断面の中の位置（右＝道の前 × 世界の上が正の x、世界の上が正の y）で表す。
// 空気の壁（道筋から離れすぎない）に使う。世界（物理・入力・見た目）を知らない。
namespace SerpentRail {

// 断面：中心（輪の上の点。世界）、道の前の向き（大蛇が逃げる向き。長さ 1）、右の向き（水平。長さ 1）。
struct Frame {
    HIKARI::GameProjectFloat3 center{};
    HIKARI::GameProjectFloat3 forward{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 right{-1.0f, 0.0f, 0.0f};
};

// 輪の始めから arc m の所の断面。
Frame At(const Serpent& serpent, float arc);
// プレイヤーを道筋の上に写す：雲に乗っていれば、いちばん近い断面と、その中の位置を chase へ書く（乗っていなければ
// railKnown を偽にする）。
void Locate(Serpent& serpent, const SerpentPlayerView& view);

} // namespace SerpentRail
} // namespace Project_TD2_2
