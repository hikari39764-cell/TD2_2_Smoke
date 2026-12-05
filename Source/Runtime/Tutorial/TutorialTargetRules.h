#pragma once

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2::TutorialTargetRules {

// 揺れの傾き（ラジアン）。time 秒目の、減衰する往復。time が負なら 0。初めは奥へ倒れる。
float WobbleAngle(float time, float degrees, float frequency, float damping);

// 揺れが目に見えなくなったか（残りの振れ幅が 0.1 度より小さい）。
bool WobbleSettled(float time, float degrees, float damping);

// 当てた側から的への水平の向きに対し、奥へ倒す回転の軸。向きが取れなければ fallback。
HIKARI::GameProjectFloat3 WobbleAxis(HIKARI::GameProjectFloat3 from, HIKARI::GameProjectFloat3 target,
                                     HIKARI::GameProjectFloat3 fallback);

// 軸のまわりに angle ラジアン回し、base に重ねた向き。
HIKARI::GameProjectQuaternion Tilted(HIKARI::GameProjectQuaternion base, HIKARI::GameProjectFloat3 axis, float angle);

// 水平の距離。
float HorizontalDistance(HIKARI::GameProjectFloat3 a, HIKARI::GameProjectFloat3 b);

} // namespace Project_TD2_2::TutorialTargetRules
