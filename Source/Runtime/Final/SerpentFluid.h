#pragma once

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/WorldView.h"
#include "SerpentComponent.h"
#include "SerpentLookComponent.h"

namespace Project_TD2_2 {

// 大蛇の体の流体の煙。域は 3 つ：入りの演出の舞台に置いて動かさない大きい域、体に付いて動く域（追跡戦）、頭に付いて
// 動く細かい域（頭のモデルの輪郭に煙を満たす）。
// 体をすべて煙で見せる時（SmokeBody）：胴と尾は、一節ぶんの煙の源を背骨に沿って並べて、舞台の域・体に付いて動く域へ
// 煙を入れて作る。煙の管（SerpentBodyShape）の体は、流体が覆っている間は出さない（目の光だけを描く）。
// そうでない時：頭と、体に沿って並んだ点から、球の煙を入れ続ける（入れた煙は世界のその場に残り、頭が通った跡が体になる）。
class SerpentFluid final {
public:
    // フレームに 1 度（SerpentLookLate から。FinalShowShape の後）。owner は流体へ送る持ち主（見た目の部品の物体）。
    // rules は規則の部品（舞台の位置を読む。確認用の動きでは nullptr）、serpent は描く状態（無ければ nullptr）。
    static void Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, const Serpent* rules,
                     const SerpentState* serpent, SerpentLook& look, float dt);
    // 域を止める（場面を出る時）。
    static void Stop(HIKARI::WorldView& world, SerpentLook& look);
    // 体をすべて流体の煙で作る設定になっている（頭は頭の煙のエフェクト、胴と尾は一節ぶんの煙の源）。
    static bool SmokeBody(const SerpentLook& look);
};

} // namespace Project_TD2_2
