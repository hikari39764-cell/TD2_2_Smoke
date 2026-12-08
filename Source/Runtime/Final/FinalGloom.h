#pragma once

#include "HIKARI/Project/WorldView.h"
#include "FinalPhaseComponent.h"

namespace Project_TD2_2 {

// 第 3 段階の島の上の戦いの暗さ（見た目だけ）：場の色を暗く沈め、島の低い所に黒い煙のむらを立ち込めさせ、島全体を
// 薄い黒い霞で包む。入りの演出から戦いへ渡る所（Settle）で暗くなり始め、逃げる所（Flee）まで続き、続きの演出に入る
// と戻る。場の色は環境の色調整の置き換え（場面の色調整に倍率を掛ける）、煙と霞は場の霞の箱（LocalFogView）で出す
// （流体の域を使わない：域の数と解算の予算は大蛇の煙に残す）。
namespace FinalGloom {

// 描画のフレームごと（進みと場の色）。dt はゲームの時間（止めている間は 0）。
void Update(HIKARI::WorldView& world, FinalPhase& final, float dt);
// 描く前（PreRender）に、霞の箱を出す。owner は FinalPhase の付いた物体。
void Render(HIKARI::WorldView& world, HIKARI::ObjectView owner, FinalPhase& final);
// 場の色を元へ戻し、霞の箱を消す。
void Stop(HIKARI::WorldView& world, HIKARI::ObjectView owner, FinalPhase& final);

} // namespace FinalGloom
} // namespace Project_TD2_2
