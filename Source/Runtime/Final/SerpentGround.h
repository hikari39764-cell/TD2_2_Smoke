#pragma once

#include "HIKARI/Project/WorldView.h"
#include "SerpentComponent.h"
#include "SerpentPlayerView.h"

namespace Project_TD2_2 {

// 島の上の戦いの大蛇の技。予告は大蛇の体と空だけで見せ、地面・画面には出さない。
// 落雷：頭が空を仰いで口の火が強まり、体が光り、プレイヤーの頭上の雲が内から光る → 先導が雲から伸びて、プレイヤーの
//       いた所を通る 1 列に続けて落ちる。
//       落ちた tick に、落ちた所から水平に半径の中にいれば当たる（転がりの無敵で抜けられる）。
// 煙弾：口の前に煙が溜まってふくらむ → 黒い煙の玉を弧を描いて続けて吐く（吐くたびに頭が反動でのけぞり、口の火が
//       噴く）。吸えば霧が増え、吸わずに当たる・そばの
//       地面で弾けると痛手。ひょうたんが満ちていれば吸えない（転がってよける）。
// 噛みつき：構える所へ寄る → 首をもたげて頭を引き、構えたまま止まって小さく震える（前触れ。頭の火が強まる）→
//       プレイヤーのいた所へ一気に飛びかかる → 地面に刺さり、体が後ろから押し上がって首が詰まる。抜こうとして
//       もがく（隙。刺さった所から吸える煙が漏れる）→ 頭を引き抜いて振り、立て直す（ここまで隙）→ 外周へ戻る。
//       構えてから立て直すまでは、首（頭のすぐ後ろ）を姿勢で動かす（SerpentMotion の首の構え）。
// ブレス：プレイヤーに近い縁の外に止まり、首をもたげて後ろへ引き、空を仰いで吸う（予備。頭の火が強まる）→ 払い
//       始めの向きを見下ろして止まる → 頭を突き出して、黒煙を吐きながら島の半分を頭ごと横に払う。正面で吸えば霧が
//       増え（1 回に breathSmokeMax まで）、吸わない・満ちた後は、中にいる間ときどき当たる。吐き切ると、頭が島の縁の
//       内へ落ちて伏せる（隙。そばにいれば撃てる）。
// 突進：頭が縁の外の雲海へ沈み（プレイヤーのすぐそばからは出ない）、地面が震え、飛び出す所の縁が崩れて煙が上がる
//       （予備）→ 縁を跳ね越えて飛び出し、プレイヤーのいた所を通って地面すれすれを一直線に横切る。体が後から通る間、
//       その線は触れると当たる壁になる（体じゅうが燃える）。向こうの縁を越えたら、姿を見せたまま外周の高さへ上がる。
// 後半（巻き付いた後。輪の内が場）：追う雷（光った時にいた所へ少しずつ遅れて落ちる）、逆吸い（口を開けて吸い込み、
//       プレイヤーを引き寄せてひょうたんの霧を奪う。口へ撃つと威力が増え、崩れの数えが多く進む。途中で打ち切らない）、
//       遅らせた噛みつき、雷の噛みつき（刺さった所から地を走る雷が四方へ）、連携（ブレス → 噛みつき、煙弾 → 落雷）。
//       輪の壁に触れると押し返され（小さな痛手）、壁から内へときどき雷が落ちる。
// 技は外周を回る間に、頭との距離と HP で重みを付けて選ぶ。間合いと強さは SerpentComponent の「島の上の戦いの技」。
namespace SerpentGround {

// 戦いを始める（技の途中を消す）。
void Begin(Serpent& serpent);
// 1 tick（動きを進める前）：落雷と煙の玉を進め、外周を回っていて技が無ければ次の技を出す。動きの要る技（噛みつき・
// ブレス・突進）を始める時は、その最初の動きを返す（呼ぶ側が動きをそれにする）。それ以外は Circle。
SerpentArenaMove Step(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt,
                      uint64_t tick);

// 技の動きの 1 tick の結果。
enum class MoveResult {
    Continue, // 続ける
    Done,     // 終わった（外周へ戻る）
    DownHere, // 刺さった所で崩れる（頭に決めた回数当たっていた）
};
// 技の動き（噛みつき・ブレス・突進）の 1 tick。travel はふだん見る向き、watch はプレイヤーを見るか（体の動きに渡す）。
MoveResult StepMove(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick,
                    HIKARI::GameProjectFloat3& travel, bool& watch);
// 体に触れた当たり（低く通る体・滑る頭）。動きを進めた後に呼ぶ。
void StepContact(Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick);
// いま技を出している（崩れを待たせる）。
bool Busy(const Serpent& serpent);
// 落雷・追う雷を呼んでいる間（雲の中が光っている間）。外周を回りながら、頭が空を仰ぐ。
bool Calling(const Serpent& serpent);
// 外周を回りながら出す技（落雷・追う雷・煙弾）の間の、頭の火の強さの狙い（技を出していなければ負の値）。
float CircleFire(const Serpent& serpent);
// 技の動き（噛みつき・ブレス・突進）の途中か。
bool Special(SerpentArenaMove move);
// 技が終わった（崩れ・逃げに入った時。出ている落雷・煙の玉はそのまま終わらせる）。chain は最後まで出し切った時
// （決めてあった連携の続きを出す）。
void Finish(Serpent& serpent, float delay, bool chain);
// 出している技を全部止める（巻き付きに入る時。落雷・地を走る雷・連携を消す）。
void Cancel(Serpent& serpent);
const char* AttackName(SerpentGroundAttack attack);
// 手応え：強さ trauma（0〜1）の揺れ（見た目が 2 乗で揺らす）と、stopFrames F のヒットストップ（0 は止めない）。
void Impact(HIKARI::WorldView& world, Serpent& serpent, float trauma, int stopFrames);

} // namespace SerpentGround
} // namespace Project_TD2_2
