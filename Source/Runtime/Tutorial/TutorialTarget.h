#pragma once

#include <cstdint>

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 練習の的。攻撃はせず、ロックオンとひょうたんの弾の練習相手になる。同じ物体の「被弾と HP」（Damageable）と
// Collider が当たりで、何発当たっても壊れない（減った HP はすぐ満たす）。当たると根元から揺れる。
// プレイヤーが近くにいる間は、ロックオンと照準の相手をボスからこの的へ替える。
struct TutorialTarget : HIKARI::Component {
    HIKARI_COMPONENT(TutorialTarget, "練習の的")
    NOTE("同じ物体に「被弾と HP」と Collider を付けてください。物体の位置が的の根元（地面）で、揺れはそこを中心に"
         "傾きます。見た目は子の物体に付けます。")
    FIELD(float, activeRange, 70.0f, "プレイヤーがこの水平距離の内にいる間、ロックオンと照準がこの的を狙う (m)",
          HIKARI::Range(1.0f, 1000.0f), HIKARI::Step(1.0f), HIKARI::Group("ロックオン"))
    FIELD(float, lockHalfHeight, 0.9f, "的の高さの半分 (m。ロック中のカメラと照準が見る高さの基準)",
          HIKARI::Range(0.05f, 20.0f), HIKARI::Step(0.05f))
    FIELD(float, wobbleDegrees, 14.0f, "当たった時に傾く角度 (度)", HIKARI::Range(0.0f, 60.0f), HIKARI::Step(0.5f),
          HIKARI::Group("当たった時の揺れ"))
    FIELD(float, wobbleFrequency, 2.2f, "揺れの速さ (往復/秒)", HIKARI::Range(0.1f, 20.0f), HIKARI::Step(0.1f))
    FIELD(float, wobbleDamping, 3.5f, "揺れが収まる速さ (1/秒。大きいほど早く止まる)", HIKARI::Range(0.1f, 30.0f),
          HIKARI::Step(0.1f))

    // 受けた命中の数（課題の流れが読む）。
    STATE(int, hits, 0)
    // いまプレイヤーが近くにいて、ロックオンと照準の相手になっているか。
    STATE(bool, active, false)
    // 揺れ始めてからの秒（揺れていない時は負）。
    STATE(float, wobbleTime, -1.0f)
    // 揺れの軸（水平。当てた側から見て奥へ倒れる向き）。
    STATE(HIKARI::Vec3, wobbleAxis, {})

    // 置いた時の向き（揺れはこれに足す）と、前の tick までに数えた命中の数。
    HIKARI::GameProjectQuaternion homeRotation{0.0f, 0.0f, 0.0f, 1.0f};
    uint64_t seenHitCount = 0;
    bool started = false;
};

} // namespace Project_TD2_2
