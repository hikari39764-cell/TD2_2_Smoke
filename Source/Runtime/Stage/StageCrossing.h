#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 島から島への渡り。プレイヤーがこの物体の箱に入ったら渡り終えたとし、後ろの壁を閉じて、渡ってきた側を霧で覆う。
// 地形はゲームの中で崩せないので、渡ってきた島は崩す代わりに霧で隠す。渡った後に負けてやり直す時は、渡り終えた
// ままにして（後ろの壁は閉じ、渡ってきた側は霧の中）、プレイヤーを戻り場所に置く。
struct StageCrossing : HIKARI::Component {
    HIKARI_COMPONENT(StageCrossing, "島の渡り（着いたら後ろを霧で覆う）")
    NOTE("プレイヤーがこの物体の箱（位置・向き・大きさ）に入ると渡り終えたとし、後ろの壁を閉じて、"
         "霧の箱の物体の範囲を霧で覆います。霧の箱は、その物体の位置・向き・大きさの箱です。")
    FIELD(HIKARI::Entity, backWall, {}, "着いたら閉じる壁（通れない壁の部品を持つ物体）", HIKARI::Group("渡り"))
    FIELD(HIKARI::Entity, fogBox, {}, "霧で覆う範囲の物体（位置・向き・大きさが霧の箱）")
    FIELD(HIKARI::Entity, respawnPoint, {},
          "渡った後に負けた時、やり直しで始める所（物体の位置と向き。空ならやり直しは初めの所から）")
    FIELD(float, coverSeconds, 4.0f, "霧が濃くなりきるまで (秒)", HIKARI::Range(0.0f, 60.0f), HIKARI::Step(0.1f),
          HIKARI::Group("霧"))
    FIELD(HIKARI::Color3, fogColor, (HIKARI::Color3{0.92f, 0.93f, 0.95f}), "霧の色")
    FIELD(float, fogDensity, 0.18f, "霧の濃さ（1 m あたり。0.18 で 20 m 先がほぼ見えない）", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.01f))
    FIELD(float, fogScattering, 2.5f, "霧の明るさ（光を散らす強さ）", HIKARI::Range(0.0f, 8.0f), HIKARI::Step(0.05f))
    FIELD(float, fogEdgeFalloff, 0.5f, "箱の縁で薄くなる幅（箱の半分の長さに対する割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(float, fogNoiseStrength, 0.8f, "濃さのむら（0 で一様）", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.01f))
    FIELD(float, fogNoiseScale, 0.02f, "むらの細かさ（1 m あたりの繰り返し。小さいほど大きな塊）",
          HIKARI::Range(0.001f, 100.0f), HIKARI::Step(0.001f))
    FIELD(HIKARI::Vec3, fogWind, (HIKARI::Vec3{1.5f, 0.0f, 0.5f}), "むらが流れる向きと速さ (m/秒)")

    // 渡り終えたか。
    STATE(bool, crossed, false)
    // 渡り終えてからの時間 (秒)。
    STATE(float, coverTime, 0.0f)
    // むらの流れた距離 (m)。止めている間は進めない。
    STATE(HIKARI::Vec3, windOffset, {})

    // やり直しの後、前に渡り終えていたかを確かめたか（シーンの始めに 1 回）。
    bool restoreChecked = false;
};

} // namespace Project_TD2_2
