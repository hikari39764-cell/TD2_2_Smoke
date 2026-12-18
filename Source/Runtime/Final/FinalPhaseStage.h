#pragma once

#include <array>
#include <cstdint>

#include "HIKARI/Project/SequenceTypes.h"
#include "HIKARI/Project/WorldView.h"
#include "../Boss/BossFrame.h"
#include "FinalPhaseComponent.h"

// 第 3 段階の入りの演出の舞台：崖の縁の印から舞台を決め、ボスとプレイヤーを置き、演出の資産の結びを作る。
namespace Project_TD2_2::FinalPhaseStage {

// 資産の結び（舞台の印・ボスの骨格の体・プレイヤーの模型・大蛇）。
using Bindings = std::array<HIKARI::GameProjectSequenceBinding, 4>;

// 舞台を決める（印の物体の真下の地面と、印の向き。印が無ければボスの足元と、プレイヤーへの向き）。ボスを舞台に置き、
// プレイヤーを置く頼みを立て、大蛇へ舞台を渡す。印の物体は測った地面へ置き直す（資産のカメラが同じ所に付く）。
void Choose(BossFrame& frame, FinalPhase& final, HIKARI::ObjectView bossObject);
// 置き直しの頼みがあれば実行する（プレイヤーを舞台の +Z へ、ボスへ向けて）。置いた次の tick に足の埋まりを直す。
void PlacePlayer(BossFrame& frame, FinalPhase& final);
// 確かめ用：プレイヤーを、水平に (centerX, centerZ) の方へ meters だけ寄せ、その所の地面の上へ置き直す。
void TestMoveInward(BossFrame& frame, float centerX, float centerZ, float meters);
// 入りの最後の咆哮で吹き飛ばす先を決める：いま立っている所から、場の真ん中 (centerX, centerZ) の方へ finalBlastKnockMeters 飛ぶ。
// 戦いを始める所（場の真ん中から、いまいる側へ finalBlastLandMeters）と、そこで大蛇の頭が向き合う所、カットのカメラも決めて、
// final.state へ書く。決められたら true（もう真ん中にいる・地面が見つからない時は false）。
bool PlanBlast(BossFrame& frame, FinalPhase& final, float centerX, float centerZ);
// プレイヤーを at の地面の上へ置き、facing（水平）へ向ける（動作の途中なら打ち切る）。
void PlaceAt(BossFrame& frame, HIKARI::GameProjectFloat3 at, HIKARI::GameProjectFloat3 facing);
// 資産の結びを作る。結べた数を返す（結べない役は飛ばす）。
uint32_t Bind(HIKARI::WorldView& world, const Boss& boss, const FinalPhase& final, Bindings& out);

} // namespace Project_TD2_2::FinalPhaseStage
