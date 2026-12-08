#pragma once

#include "SerpentComponent.h"

namespace Project_TD2_2 {

// 大蛇の頭の動きと体（背骨）。頭が通った所を記録し、そこから背骨の点を等しい間で取り直す。演出の間は決まった道筋
// （SerpentPath）、追跡戦は島の周りの輪をたどる。世界（物理・入力・見た目）を知らない。
namespace SerpentMotion {

// 頭が通った所の記録を消し、体の長さを 0 にする。
void ResetTrail(Serpent& serpent);
// 頭を position へ置き、velocity（m/秒）を進む向きと速さにする。上の向きは前の上の向きを回して続け、世界の上へ
// ゆっくり戻す（真上・真下を向いている間は戻さない）。頭の通った所を記録し、背骨を作り直す。
void SetHead(Serpent& serpent, HIKARI::GameProjectFloat3 position, HIKARI::GameProjectFloat3 velocity, float dt);

// 首の構え（技の間、首を頭の通った跡ではなく姿勢で作る）。
// 始める：頭から length m 後ろの背骨の点を胸（首の付け根）にする。体がまだ短ければ構えず、偽を返す。
bool BeginNeck(Serpent& serpent, float length);
// 構えの間の 1 tick：頭を position へ置き、forward（長さ 1）へ向ける。首は胸から頭へ、長さを保った曲線で渡す（頭を
// 胸へ引けば弧を描いてたわみ、首の長さより遠くへ出せば伸び切って胸を引きずり、胴が後からついて来る）。lift は首が
// たわむ向きを上へ起こす量（0 で体の向きのまま。1 で 45 度ほど）、side は横へ逃がす量（S 字。左が正）。構えていない間は
// SetHead と同じ。
void PoseHead(Serpent& serpent, HIKARI::GameProjectFloat3 position, HIKARI::GameProjectFloat3 forward, float lift,
              float side, float dt);
// 構えの間、胸を進む向きへ meters 進める（首がたわみ、胴が後から押し上がって来る。その tick の PoseHead の前に呼ぶ）。
void AdvanceChest(Serpent& serpent, float meters);
// 終える：今の首の形を頭の通った跡へ写し、頭が先頭に戻る（SetHead を呼んでも、同じことをしてから進める）。
void EndNeck(Serpent& serpent);

// 決まった道筋の 1 tick（時刻は演出の資産の時刻にならして合わせる）。
void StepScripted(Serpent& serpent, float dt);
// 決まった道筋を seconds 秒まで一度に進めた姿にする（演出を飛ばした時。体もその道筋の上に伸ばす）。
void JumpScripted(Serpent& serpent, float seconds);

// 追跡戦の輪を作り、輪を回る向きと、始めの速さ・体の長さを決める（位置・向き・速さは今のまま続ける）。player は
// プレイヤーの体の中心（いなければ hasPlayer を偽）。
void BeginChase(Serpent& serpent, HIKARI::GameProjectFloat3 player, bool hasPlayer);
// 追跡戦の 1 tick：プレイヤーとの距離を保つ速さ（逃げる速さの上限 chase.fleeSpeed まで）を決め、輪の上の先の点
// （遠すぎる間はプレイヤーの前の輪の点）へ頭を回す。プレイヤーが進む先へ回り込んだら向きを変え、近くへ寄られたら
// 反対側へよける（どちらも、疲れるほどしなくなる）。chase.forcing の間は輪を離れ、決めた速さでプレイヤーの少し上へ
// 向かう。player はプレイヤーの体の中心（いなければ、頭の後ろの点を渡す）。
void StepChase(Serpent& serpent, HIKARI::GameProjectFloat3 player, float dt, uint64_t tick);
// 疲れの進み（0 が追い始め、1 が疲れ切った。逃げる速さの上限から）。
float FleeProgress(const Serpent& serpent);
// 今、大蛇がプレイヤーとの間に保とうとする距離 (m。疲れるほど短い)。
float KeepDistance(const Serpent& serpent);

// 輪の上の、輪の始めから arc m の点（輪の長さで回る）。輪が無ければ原点。
HIKARI::GameProjectFloat3 LoopPoint(const SerpentChaseRuntime& chase, float arc);
// 輪の上の、point にいちばん近い点の、輪の始めからの長さ (m)。
float LoopNearestArc(const SerpentChaseRuntime& chase, HIKARI::GameProjectFloat3 point);
// 同じだが、輪の長さ around の前後 window m の中だけを探す（輪の反対側へ跳ばない）。
float LoopNearestArcAround(const SerpentChaseRuntime& chase, HIKARI::GameProjectFloat3 point, float around,
                           float window);
// 輪の上の、輪の始めから arc m の所の、輪の向き（長さ 1。輪の始めから先へ進む向き）。
HIKARI::GameProjectFloat3 LoopTangent(const SerpentChaseRuntime& chase, float arc);
// 体の上の、頭から arc m の点（背骨の点の間は直線。体の長さを超えれば尾）。
HIKARI::GameProjectFloat3 BodyPoint(const SerpentState& state, float arc);

} // namespace SerpentMotion
} // namespace Project_TD2_2
