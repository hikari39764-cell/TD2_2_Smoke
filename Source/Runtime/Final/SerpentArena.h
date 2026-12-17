#pragma once

#include "HIKARI/Project/WorldView.h"
#include "SerpentComponent.h"
#include "SerpentPlayerView.h"

namespace Project_TD2_2 {

// 島の上の戦いの大蛇：島の外周を回る動き、弾の当たり（頭は満額・胴は割合）、HP と体勢（頭に決めた回数当てると、
// いまの動きが終わってから崩れる）、HP が空になったら空へ逃げる。当たりの球（ShotTargets）を毎 tick 出し直し、
// 大蛇の物体を頭の所へ置く（ロックオンの的）。
namespace SerpentArena {

// 戦いを始める（頭の位置・向き・速さは今のまま続ける。体の長さは、今の長さから戦いの長さへ縮める）。
void Begin(Serpent& serpent);
// 1 tick：受け箱の当たりを HP と体勢へ入れ、動きを進め、体の動き（SerpentSway）を重ね、当たりの球を出し直し、
// 物体を頭へ置く。view はプレイヤー（頭が見る所と、のけぞる向き）。
void Step(HIKARI::WorldView& world, HIKARI::ObjectView object, Serpent& serpent, const SerpentPlayerView& view,
          float dt, uint64_t tick);
// 戦いを離れる時に、当たりの球を引っ込める。
void Leave(HIKARI::ObjectView object);
// 入りの演出の終わり：頭を to へ seconds 秒で運び（いまの速さからなめらかに）、プレイヤーを見据えて構える。skyward は頭を
// 反らす傾き（水平 1 に対する上。0 でプレイヤーを見る）。続けて呼ぶと、そこから次の所へ運ぶ。EndStare まで続く。
void Stare(Serpent& serpent, HIKARI::GameProjectFloat3 to, float seconds, float skyward, uint64_t tick);
// 見据える構えを終えて、外周を回る動きへ戻す（構えていなければ何もしない）。
void EndStare(Serpent& serpent, uint64_t tick);
// HP が空になった（空へ逃げている）。
bool Defeated(const Serpent& serpent);
// HP を空にする（確かめ用）。
void Empty(Serpent& serpent, uint64_t tick);
// 頭を desired（長さ 1）へ回しながら、速さを targetSpeed へ寄せて 1 tick 進める（arenaTurnDegreesPerSecond に
// turnScale を掛けた速さで回り、arenaAcceleration で速さを変える。swayMaxSpeed まで）。
void Steer(Serpent& serpent, HIKARI::GameProjectFloat3 desired, float targetSpeed, float turnScale, float dt);
// 見えている頭（煙の頭）の真ん中と口先：頭の位置（首の付け根）から、見る向きへ arenaFaceMeters・arenaSnoutMeters。
HIKARI::GameProjectFloat3 FaceCenter(const Serpent& serpent);
HIKARI::GameProjectFloat3 Snout(const Serpent& serpent);
// 巻き付きの螺旋を降り切って、頭が叩きつけられる所（螺旋に入った後だけ）。
HIKARI::GameProjectFloat3 CoilLanding(const Serpent& serpent);
// HP の残り（0〜1。戦いの前は 1）。
float HealthFraction(const Serpent& serpent);
// 巻き付きの動き（天へ伸びる・螺旋・叩きつけ）の間か。
bool Coiling(SerpentArenaMove move);
const char* MoveName(SerpentArenaMove move);

} // namespace SerpentArena
} // namespace Project_TD2_2
