#pragma once

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2::TutorialSlashRules {

// 刃の幅の線（中心 position から across の向きに ±width/2）で、point に一番近い所。
HIKARI::GameProjectFloat3 ClosestOnBlade(HIKARI::GameProjectFloat3 position, HIKARI::GameProjectFloat3 across,
                                         float width, HIKARI::GameProjectFloat3 point);

// 刃の幅の線と、プレイヤーの体の縦の軸（原点 player から low〜high）の最短距離が、厚みの半分＋体の半径より近いか。
bool TouchesBody(HIKARI::GameProjectFloat3 position, HIKARI::GameProjectFloat3 across, float width, float thickness,
                 HIKARI::GameProjectFloat3 player, float low, float high, float radius);

// 吸い込みで捕まえられるか。口 mouth から刃の一番近い所 closest までが range 以内で、吸う向き aim（長さ 1）から
// angleDegrees 以内。near 以内なら向きを問わない。
bool CanCatch(HIKARI::GameProjectFloat3 mouth, HIKARI::GameProjectFloat3 aim, HIKARI::GameProjectFloat3 closest,
              float range, float angleDegrees, float near);

// 引き込みの位置（t は 0..1。初めゆっくり・終わり速く）。
HIKARI::GameProjectFloat3 PullPosition(HIKARI::GameProjectFloat3 from, HIKARI::GameProjectFloat3 mouth, float t);

// 当たった時に実際に減らす量：HP を maxHealth × minShare より下げない（もう下なら 0）。
float ClampedDamage(float health, float maxHealth, float damage, float minShare);

// プレイヤーへ向かう水平の向き（長さ 1）。取れなければ fallback。
HIKARI::GameProjectFloat3 FlatDirection(HIKARI::GameProjectFloat3 from, HIKARI::GameProjectFloat3 to,
                                        HIKARI::GameProjectFloat3 fallback);

// 正面から見た刃の芯の明るさ（視線と飛ぶ向きの間の角度 angleDegrees が hide 以下で 0、full 以上で 1）。
float EdgeOnFace(float angleDegrees, float hideDegrees, float fullDegrees);

} // namespace Project_TD2_2::TutorialSlashRules
