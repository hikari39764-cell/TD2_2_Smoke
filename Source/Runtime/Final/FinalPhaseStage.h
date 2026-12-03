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
// 資産の結びを作る。結べた数を返す（結べない役は飛ばす）。
uint32_t Bind(HIKARI::WorldView& world, const Boss& boss, const FinalPhase& final, Bindings& out);

} // namespace Project_TD2_2::FinalPhaseStage
