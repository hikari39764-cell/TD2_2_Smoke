#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 道をふさぐ通れない壁。同じ物体の Collider（箱）が当たりで、閉じている間は霧の箱で霞の壁を見せる。開くと当たりごと外す。
// 閉じる・開くは、ほかのシステムが closed を書き換える（次の固定 tick で当たりが動く）。
struct StageBarrier : HIKARI::Component {
    HIKARI_COMPONENT(StageBarrier, "通れない壁")
    NOTE("同じ物体の Collider（箱・大きさ 1 × 1 × 1）が当たりです。壁の大きさは物体の大きさ（scale）で決めます。"
         "閉じている間は通れず、開くと当たりごと外れます。霞の壁は局所の霧で、幅と高さは物体の大きさと同じです。")
    FIELD(bool, closedAtStart, true, "始めから閉じている")
    FIELD(bool, showWall, true, "閉じている間、霞の壁を見せる（切ると見えない壁）")
    FIELD(HIKARI::Color3, wallColor, (HIKARI::Color3{0.80f, 0.84f, 0.88f}), "霞の壁の色")
    FIELD(float, wallDensity, 1.5f, "霞の壁の濃さ（1 m あたり）", HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.01f))
    FIELD(float, wallDepth, 4.0f, "霞の壁の厚み (m。見た目だけで、当たりの厚みは物体の大きさ)",
          HIKARI::Range(0.1f, 50.0f), HIKARI::Step(0.1f))
    FIELD(float, wallEdgeFalloff, 0.5f, "霞の壁の縁で薄くなる幅（半分の長さに対する割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(float, wallNoiseStrength, 0.5f, "霞の壁のむら（0 で一様）", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.01f))
    FIELD(float, wallNoiseScale, 0.25f, "霞の壁のむらの細かさ（1 m あたりの繰り返し）", HIKARI::Range(0.001f, 100.0f),
          HIKARI::Step(0.01f))

    // いま閉じているか。始めに closedAtStart から決まり、ほかのシステムが書き換える。
    STATE(bool, closed, true)
    // 置いた位置（閉じている時の位置）を覚えたか。
    STATE(bool, started, false)
    // 当たりがいま閉じた位置にあるか。
    STATE(bool, placedClosed, true)
    STATE(HIKARI::Vec3, homePosition, {})
};

} // namespace Project_TD2_2
