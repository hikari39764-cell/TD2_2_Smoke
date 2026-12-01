#pragma once

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2 {

// 規則の剣の構え（体の向きの局所。足元が原点、+X が左、+Z が前）。当たりの線は付け根 grip から刀の向き direction へ
// 伸びる（見える刀の握りの中央は、grip から刀の向きへ BossBody.bodySwordGripAlong 先）。
// 既定値は剣を下ろした構え。待機クリップが無い時の位置は BossPose が swordShoulder から決める。
struct BossSwordPose {
    HIKARI::GameProjectFloat3 grip{-0.855f, 2.372f, 0.186f};
    HIKARI::GameProjectFloat3 direction{-0.0594f, -0.9397f, 0.3368f};
    // 斬る向き（刃を向ける先。刀に直交する長さ 1。クリップの刀が動いている間だけ。0 は決まっていない）。
    HIKARI::GameProjectFloat3 edge{};
    // 当たりの線を剣先の先へ伸ばす長さ (m。霧をまとった刀)。
    float reach = 0.0f;
};

} // namespace Project_TD2_2
