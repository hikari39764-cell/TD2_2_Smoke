#pragma once

#include "HIKARI/Project/ValueTypes.h"
#include "TutorialFlow.h"

namespace Project_TD2_2::TutorialFlowRules {

// 課題の数（step がこれに届くと全部終わり）。
inline constexpr int kStepCount = 7;
// 課題の番号。
inline constexpr int kStepWalk = 0;
inline constexpr int kStepLock = 1;
inline constexpr int kStepShoot = 2;
inline constexpr int kStepAbsorb = 3;
inline constexpr int kStepDodge = 4;
inline constexpr int kStepSwallow = 5;
inline constexpr int kStepHeal = 6;

// 課題 step の目標の数（1 か 2）。
int GoalCount(int step);
// 課題 step の goal 番目（0 か 1）の目標の量。
float GoalTarget(const TutorialFlow& flow, int step, int goal);
// 目標の量が数（当てる数・回避の数・吸った斬撃の数）か。数なら画面に「2/3」と出す。
bool GoalIsCount(int step, int goal);
// いまの量。
float GoalValue(const TutorialFlow& flow, int goal);
// 目標の進み（0..1）。
float GoalFraction(const TutorialFlow& flow, int goal);
// いまの課題の目標が全部届いたか。
bool StepDone(const TutorialFlow& flow);

// 水平に動いた距離。maxStep より大きい（置き直し）なら 0。
float WalkedDistance(HIKARI::GameProjectFloat3 from, HIKARI::GameProjectFloat3 to, float maxStep);
// 水平の向き from から to へ回った角度 (度、0..180)。向きが取れなければ 0。
float TurnedDegrees(HIKARI::GameProjectFloat3 from, HIKARI::GameProjectFloat3 to);
// 練習の斬撃を撃たせる課題か（回避・斬撃を吸う。回復は HP が満タンの間だけ撃たせる）。
bool StepUsesSlashes(int step);

} // namespace Project_TD2_2::TutorialFlowRules
