#pragma once

#include "SerpentComponent.h"

namespace Project_TD2_2 {

// 島の上の戦いの大蛇の体の動き。頭が通った道を体がなぞるだけだと、レールの上の列車のように見えるので、規則の側で
// 背骨の点に次を重ねる（弾の当たり・煙の管・流体の煙が、同じ背骨を使う）。
// ・頭から尾へ流れる横と縦の波（首から尾へ大きくなる。波は進むより少し速く後ろへ流れる）
// ・頭に当たった時ののけぞりの波（首から尾へ伝わる）
// 頭の位置は動かさない。頭の見る向き（見る点を滑らかに追う）と、曲がる時の内側への傾きは、SerpentState の
// faceForward・faceUp に書く（見た目が読む）。外周を回る速さには、波の一押しごとの伸びを掛ける。
namespace SerpentSway {

// 戦いの始め：巡航の速さ（上限まで）と見る向きを、今の頭から決める。
void Begin(Serpent& serpent);
// 外周を回る間の頭の速さ：巡航の速さを target へ寄せ（arenaAcceleration）、波の一押しの伸びを掛ける（swayMaxSpeed まで）。
float CircleSpeed(Serpent& serpent, float target, float dt);
// 外周を回る以外の動きの間：巡航の速さを今の頭の速さにそろえる（戻った時に速さが跳ばない）。
void Follow(Serpent& serpent);
// 当たった：のけぞりを始める（from は撃った側の所。scale は、頭の反りと体を走る波の倍率。ふだんの頭への命中が 1）。
void Kick(Serpent& serpent, HIKARI::GameProjectFloat3 from, float scale = 1.0f);
// 体を伝う波だけを出す（頭は反らない）：頭が地面に刺さった勢いが、首の付け根から尾へ伝わる。away は波が体を持ち上げる
// 向きに足す水平の向き、scale は波の幅の倍率（頭に当たった時の波が 1）。前の波が尾を過ぎるまでは出さない。
void Ripple(Serpent& serpent, HIKARI::GameProjectFloat3 away, float scale);
// 動きの後の 1 tick：波の位相を進め、背骨の点に波とのけぞりを重ね、頭の見る向きと傾きを書く。travel は、ふだん
// 見る向き（うねりで振れない、進む先の向き）。watch の間は lookAt（プレイヤー）を見る。
void Apply(Serpent& serpent, HIKARI::GameProjectFloat3 travel, bool watch, HIKARI::GameProjectFloat3 lookAt,
           float dt);
// 確かめ用の記録。
void Trace(const Serpent& serpent, uint64_t tick);

} // namespace SerpentSway
} // namespace Project_TD2_2
