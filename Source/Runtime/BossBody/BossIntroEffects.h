#pragma once

#include "HIKARI/Project/WorldView.h"
#include "BossBodyComponent.h"
#include "../Boss/BossComponent.h"
#include "../Boss/BossIntroComponent.h"

namespace Project_TD2_2 {

// 登場の Sequence の拍から、体や画面に出す効果を頼む。
namespace BossIntroEffects {

// 体に付く効果の置き場所を決める所（BossIntroVisuals::ApplyPose）で、描画のフレームごとに呼ぶ（毎フレームの頼みは、
// その前に BossCinematicFx::BeginFrame が 0 に戻す）：目の光を決め、遅れて出る衝撃の輪の時計を進め、演技の時計
// showSeconds で効果の拍を進める。
void Update(Boss& boss, BossIntro& intro, float showSeconds, float seconds);
// 流体への提出の口（PreRender で呼ぶ。登場の効果で流体を使う時はここから出す）。body は体の見た目の設定（目の色・
// 刀の長さ。
// 体の部品が無ければ既定の設定）。
void Render(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, const BossBody& body, BossIntro& intro,
            float seconds);
// 登場だけの手応え（描画のフレームごと。LateUpdate。BossCinematicFx::SubmitFeedback の前に呼ぶ）：
// 抜刀の衝撃の輪・剣先の星・見得の張りつめを効果の口へ書き、演出のカメラの姿勢を控え、演出の動きのぼかしを頼む。
void SubmitFeedback(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, const BossBody& body,
                    BossIntro& intro, float unscaledSeconds);

} // namespace BossIntroEffects
} // namespace Project_TD2_2
