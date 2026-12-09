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

// 一時停止の画面から場面を離れられるか（決着の前：戦いの前か戦っている間）。
bool CanLeaveFromPause();
// 一時停止の画面から：やり直す（負けた時と同じ、いまの戦いの段から）か、タイトルへ移る（toTitle）のを頼む。止めている間
// （固定 tick が回らない間）に呼ぶ。受け付けられたら、やり直し方を Play の覚え書きに書いて true。
bool LeaveFromPause(HIKARI::WorldView& world, bool toTitle);

} // namespace Project_TD2_2::FlowSystem
