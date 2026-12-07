#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

// 開幕の演出の、描画のフレームの分（規則は OpeningRules）。場面の Opening を全部回る。
namespace Project_TD2_2::OpeningShow {

// PostUpdate（プレイヤーの見た目の前）：飛ばす入力を覚え、見た目の時計を演出の資産の時刻に合わせ、プレイヤーの模型を
// このフレームの時刻の表の姿に置き、プレイヤーのクリップを頼む。
void Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
// LateUpdate（ボスの後、プレイヤーの見た目の前）：覆い、最後のカメラの姿勢を控え、レンズの効果・速さの線を出し、
// ゲームのカメラへの渡しを頼む（プレイヤーのカメラは次のフレームに読む）。
void Late(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
// PreRender：霧を突き破る吸い込みと押し、着地の押しを流体へ送る（このフレームの分）。
void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::OpeningShow
