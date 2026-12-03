#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"
#include "FlowComponent.h"

namespace Project_TD2_2::FlowSystem {

// 1 戦の流れ：開始（近づく・最初の一撃）まで待つ → 戦い → 負け（HP 0・落下）か勝ち（ボス HP 0）→ シーンを読み直す。
// シーンに Flow 部品が置いてあればそれを（値の調整用）、無ければ fallback の既定値の流れで、プレイヤーとボスの
// 両方がいる場面だけで動く。値はゲーム全体の値（Params。Player.*・Boss.*）から読み、段階は Fight.State に出す。
// HUD もここから画面へ出す。
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Flow& fallback);
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Flow& fallback);

} // namespace Project_TD2_2::FlowSystem
