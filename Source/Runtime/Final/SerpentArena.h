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
// HP が空になった（空へ逃げている）。
bool Defeated(const Serpent& serpent);
// HP を空にする（確かめ用）。
void Empty(Serpent& serpent, uint64_t tick);
// HP の残り（0〜1。戦いの前は 1）。
float HealthFraction(const Serpent& serpent);
const char* MoveName(SerpentArenaMove move);

} // namespace SerpentArena
} // namespace Project_TD2_2
