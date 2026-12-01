#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::GourdSystem {

// 吸い込みの規則・ヒョウタンの置き場所・見た目の段ごとの中身。呼ぶ順は GameLoop.cpp の表に従う。
void Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PreFixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PostFixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void OnWorldDetached(HIKARI::WorldView& world);

} // namespace Project_TD2_2::GourdSystem
