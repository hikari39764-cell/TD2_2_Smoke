#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"
#include "BossBrain.h"
#include "BossTreeBrain.h"

namespace Project_TD2_2 {

// どの技を出すかを聞く相手：ふだんは行動ツリー、確かめ用の項目が入っているボスだけ確かめ用。世界につき 1 組
// （GameLoop.cpp の GameLoop が持つ）。
struct BossBrains {
    BossTestBrain test;
    BossTreeBrain tree;
    // 行動ツリーの節を登録したか（ボスの居る場面の最初の tick に 1 度だけ）。
    bool attached = false;
};

} // namespace Project_TD2_2

namespace Project_TD2_2::BossSystem {

// ボスの本体の規則：表の読み込み、HP・フェーズ・気絶、技の実行、斬撃、体の姿勢、場の霧への煙と霞のエフェクト。
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, BossBrains& brains);
void Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void OnWorldDetached(HIKARI::WorldView& world);

} // namespace Project_TD2_2::BossSystem
