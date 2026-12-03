#pragma once

#include "HIKARI/Project/WorldView.h"
#include "FinalPhaseComponent.h"

namespace Project_TD2_2 {

struct Boss;
struct BossBody;

// 第 3 段階の入りの演出の、描画のフレームの分（規則は FinalPhaseRules）：見た目の時計（state.showSeconds）を演出の
// 資産の時刻に合わせ、資産が最後に見せたカメラの姿勢を控え、骨格の体とプレイヤーの模型へクリップの区間を頼み、崖から
// 落ちる骨格の体を置く。効果（弾の光・煙の柱・雲）は見た目の側が、この時計と FinalPhaseRules::Cue・CueProgress で
// 決める（時刻を数で書かない）。
namespace FinalPhaseShow {

// BossBodyVisuals::Update より前：見た目の時計・最後のカメラの姿勢・渡しの秒・ゲームのカメラが向いておく所
// （state.focus）・プレイヤーの模型のクリップ（PlayerAnim.<クリップ>）。
void Update(HIKARI::WorldView& world, FinalPhase& final, float seconds);
// 変わり目の演出の頼み（BossPhaseShiftVisuals::Advance）の後：骨格の体へ、資産のクリップの区間（Anim.<クリップ>）を
// 頼む。始まっている区間のうち一番遅いもの（終わった後も次の区間までは最後の姿）。演出が終われば 1 度だけ外す。
void DriveBoss(BossBody& look, FinalPhase* final, float seconds);
// BossAnimBody::Update の後：崖から落ちる間は、骨格の体を見た目の時計の落下（放物線と後ろへの回転）で置き直す
// （look.anim.placed も直す：体に付く効果の置き場所がそれを読む）。
void PlaceFalling(HIKARI::WorldView& world, const Boss& boss, BossBody& look, const FinalPhase* final);
// 落下の足元の変換（資産の秒 seconds。大きさは 1）。落ちていなければ false。見た目の側が効果を体に付ける時にも使う。
bool FallingFeet(const FinalPhase& final, float seconds, HIKARI::GameProjectTransform& out);
// Play が止まる：プレイヤーの模型へのクリップの頼みを外す。
void Stop(HIKARI::WorldView& world, FinalPhase& final);

} // namespace FinalPhaseShow
} // namespace Project_TD2_2
