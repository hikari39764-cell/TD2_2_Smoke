#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"
#include "GourdComponent.h"

namespace Project_TD2_2::GourdSystem {

// 吸い込みの規則・ヒョウタンの置き場所・見た目の段ごとの中身。呼ぶ順は GameLoop.cpp の表に従う。
void Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PreFixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PostFixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void OnWorldDetached(HIKARI::WorldView& world);

// 体が持つ所（Gourd の carry*）の軸：プレイヤーの向き facing から 右・上・前。delta（世界の差）をその軸の値にする・戻す。
HIKARI::GameProjectFloat3 ToCarryAxes(HIKARI::GameProjectFloat3 delta, HIKARI::GameProjectFloat3 facing);
HIKARI::GameProjectFloat3 FromCarryAxes(HIKARI::GameProjectFloat3 local, HIKARI::GameProjectFloat3 facing);
// 描画のフレームの終わりに、持つ所（carry*）へ描画のヒョウタンを置き直す（PlayerLook が、その描画のフレームの体の
// 姿で carry* を書いた後に呼ぶ。playerPosition はその時の描画のプレイヤーの位置）。ばね・膨らみは進めない。
void PlaceCarried(HIKARI::ObjectView object, Gourd& gourd, HIKARI::GameProjectFloat3 playerPosition,
                  HIKARI::GameProjectFloat3 facing);

} // namespace Project_TD2_2::GourdSystem
