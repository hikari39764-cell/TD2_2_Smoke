#pragma once

#include "HIKARI/Project/WorldView.h"
#include "OpeningComponent.h"

// 開幕の演出の表と舞台：表を読み、ある時刻のプレイヤーの体の中心と回りを、止まった舞台の空間から世界へ出す。
// 世界（物理・入力・見た目）には触れない。
namespace Project_TD2_2::OpeningTable {

// 表を読む（読めなければ警告を書いて false）。
bool Load(HIKARI::WorldView& world, Opening& opening);
// 表の最後の時刻（秒）。
float EndSeconds(const OpeningState& state);
// 時刻 seconds の表の行（前後の行の間は、位置は線形に、回りは短い方で混ぜる。表の外は端の行）。
OpeningTrackRow RowAt(const OpeningState& state, float seconds);

// 舞台の空間の点・回りを世界へ。
HIKARI::GameProjectFloat3 ToWorld(const OpeningState& state, HIKARI::GameProjectFloat3 local);
HIKARI::GameProjectQuaternion RotationToWorld(const OpeningState& state, HIKARI::GameProjectQuaternion local);

// 時刻 seconds のプレイヤーの体の中心と回り（世界。大きさは 1）。
HIKARI::GameProjectTransform PlayerAt(const OpeningState& state, float seconds);
// 時刻 seconds のプレイヤーの体の中心が動く向き（世界の単位ベクトル。止まっていれば 0）。
HIKARI::GameProjectFloat3 PlayerHeading(const OpeningState& state, float seconds);

} // namespace Project_TD2_2::OpeningTable
