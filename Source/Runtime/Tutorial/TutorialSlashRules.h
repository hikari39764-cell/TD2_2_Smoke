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

// 撃つ前の動きの形（エディタの値をまとめたもの）。
struct WindupShape {
    float turns = 3.0f;           // 大回転の量（回転）
    float counterTurns = 0.12f;   // 溜めで逆に回る量（回転）
    float anticipateShare = 0.3f; // 動き全体のうち溜めの割合
    float tiltDegrees = 25.0f;    // 回る間に Z 軸まわりへ傾く角度（度）
    float squash = 0.3f;          // 溜めで縦に縮む量（0.3 で高さ 0.7 倍）
    float stretch = 0.35f;        // 回り終わりに縦に伸びる量（0.35 で高さ 1.35 倍）
};

// ある瞬間の姿勢：上の軸まわりに回った量（回転）・Z 軸まわりの傾き（度）・縦の伸び（0 でそのまま、負で縮む）。
struct SpinPose {
    float turns = 0.0f;
    float tiltDegrees = 0.0f;
    float stretch = 0.0f;
};

// 撃つ前（t は 0..1）：溜め（縮みながら少し逆に回り、反対へ傾く）→ 大回転（傾きながら回り、縦に伸びていく）。
// t = 1 で turns 回り切り、傾き 0、伸びは stretch。
SpinPose WindupPose(float t, const WindupShape& shape);

// 撃った後 seconds 秒：伸びた所から弾みながら元の大きさへ戻る（recoverSeconds で 0、その間に bounces 回揺れる）。
SpinPose RecoverPose(float seconds, float recoverSeconds, float bounces, float stretch);

// 縦の伸びから大きさの倍率（横は体積が変わらないように細る・太る）。
HIKARI::GameProjectFloat3 StretchScale(float stretch);

// 正面から見た刃の芯の明るさ（視線と飛ぶ向きの間の角度 angleDegrees が hide 以下で 0、full 以上で 1）。
float EdgeOnFace(float angleDegrees, float hideDegrees, float fullDegrees);

} // namespace Project_TD2_2::TutorialSlashRules
