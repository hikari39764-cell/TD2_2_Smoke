#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"
#include "FinalEndingComponent.h"

namespace Project_TD2_2 {

// 第 3 段階の締めの演出の、描画のフレームの分（規則は FinalEndingRules）。舞台は速く動くので、固定 tick の体に任せると
// 画の中でがたつく：描画のフレームごとに、その時刻の舞台・プレイヤーの模型・雲の根・ひょうたんを置き直す。
namespace FinalEndingShow {

// PostUpdate（BossSystem::Update。プレイヤーの見た目・雲の見た目より前）：見た目の時計を演出の資産の時刻に合わせ、
// 舞台の物体・プレイヤーの模型と雲の根・ひょうたんをこのフレームの時刻の姿に置き、プレイヤーのクリップを頼む。
void Update(HIKARI::WorldView& world, FinalEnding& ending, const HIKARI::FrameContext& frame);
// LateUpdate（BossSystem::LateUpdate）：最後のカメラの姿勢を控え、レンズの効果を出し、ゲームのカメラへの渡しを頼む。
// seconds はこのフレームのゲームの時間。
void Late(HIKARI::WorldView& world, FinalEnding& ending, float seconds);
// 舞台の物体を、時刻 seconds の舞台へ置く（規則が演出を始めた tick にも呼ぶ）。
void PlaceStage(const FinalEnding& ending, float seconds);
// Play が止まる：プレイヤーの模型へのクリップの頼みを外す。
void Stop(HIKARI::WorldView& world, FinalEnding& ending);

} // namespace FinalEndingShow
} // namespace Project_TD2_2
