#pragma once

#include "../Boss/BossFrame.h"
#include "../Player/Player.h"
#include "FinalPhaseComponent.h"

namespace Project_TD2_2 {

// 第 3 段階の島の上の戦いで、大蛇が島に巻き付く間（天へ伸びる → 螺旋で降りる → 叩きつける → 吠える）を 4 つのカットで
// 見せる：プレイヤーの肩越しに見上げる → 頭の前を飛びながら迫る顔 → 輪の内の低い所から叩きつけ → 長いレンズで、小さな
// プレイヤーの向こうに迫って吠える頭。巻き付きに入る
// 命中で止めと白黒の閃きを出し、見せる間はプレイヤーを止める（当たらない）。終わるとゲームのカメラへ混ぜて戻す。
// 値は FinalPhase の「島の上の戦いの巻き付きの見せ方」。
namespace FinalCoilShow {

// 1 tick（島の上の戦いの間）：大蛇の動きからカットを決め、置く所を覚え、プレイヤーを止める。
void Step(BossFrame& frame, FinalPhase& final);
// 描画のフレームごと：いまのカットのカメラの姿勢をプレイヤーへ渡す（FinalShowCamera::Update の後）。
// dt はゲームの時間の秒、alpha は tick の間の描画の時刻（大蛇の頭を補う）。
void Update(FinalPhase& final, Player& player, float dt, float alpha);
// 巻き付きを見せている間（プレイヤーを止めている間）か。
bool Holding(const FinalPhase& final);

} // namespace FinalCoilShow
} // namespace Project_TD2_2
