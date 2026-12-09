#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 戦いの HUD のボスの名前の札：登場の演出で大剣を抜いた後（演出の資産のイベント区間「Name」）から、ふりがな付きの
// 日本語の名前と、その下の英語の名前を出す。変わり目の演出では、一閃が爆ぜた後（「Shift.Name」）から第二形態の名前を
// 出す。演技が済んでカメラがゲームへ戻り始めると消え、消えきってからボスの HP の条が開く。名前の絵は白い字（周りに暗い
// にじみ入り）で、色は tint で付ける。
struct BossNameCard : HIKARI::Component {
    HIKARI_COMPONENT(BossNameCard, "戦いの HUD（ボスの名前）")
    NOTE(
        "画面は 1920 × 1080 の論理ピクセルで置きます。出す・消すはボスが書くゲーム全体の値 Boss.NameShown で決まり"
        "ます（登場の演出のイベント区間「Name」・変わり目の演出の「Shift.Name」から、演技が済むまで）。出る時刻は、演出の"
        "作業場でその区間を動かして変えます。名前が出ている間と消えていく間は、ボスの HP の条を出しません。")

    FIELD(HIKARI::Texture, nameImage, {}, "日本語の名前（ふりがな付き）の絵", HIKARI::Group("絵"))
    FIELD(HIKARI::Texture, subImage, {}, "英語の名前の絵（空なら出さない）")
    FIELD(HIKARI::Texture, secondNameImage, {}, "第二形態（変わり目の演出）：日本語の名前の絵（空なら第一形態の絵）")
    FIELD(HIKARI::Texture, secondSubImage, {}, "…英語の名前の絵（空なら出さない）")
    FIELD(HIKARI::Color, tint, (HIKARI::Color{0.93f, 0.90f, 0.86f, 1.0f}), "字の色（絵の白い所に掛ける）")
    FIELD(float, subAlpha, 0.82f, "英語の名前の濃さの倍率", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.01f))

    FIELD(float, centerX, 960.0f, "名前の真ん中の横の位置 (px)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(0.5f),
          HIKARI::Group("置き場所"))
    FIELD(float, nameCenterY, 770.0f, "日本語の名前の絵の真ん中の高さ (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(0.5f))
    FIELD(float, nameWidth, 880.0f, "…絵の幅 (px)", HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, nameHeight, 135.5f, "…絵の高さ (px。絵の縦横の比に合わせる)", HIKARI::Range(1.0f, 1080.0f),
          HIKARI::Step(0.5f))
    FIELD(float, subCenterY, 871.5f, "英語の名前の絵の真ん中の高さ (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(0.5f))
    FIELD(float, subWidth, 559.5f, "…絵の幅 (px)", HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, subHeight, 72.5f, "…絵の高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, secondSubWidth, 488.5f, "第二形態の英語の名前の絵の幅 (px。高さは上と同じ)",
          HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))

    FIELD(float, revealSeconds, 1.3f, "出る時：日本語の名前が左から現れきるまで (秒)", HIKARI::Range(0.05f, 10.0f),
          HIKARI::Step(0.05f), HIKARI::Group("動き"))
    FIELD(float, revealSoftness, 0.28f, "…現れていく境の柔らかさ（絵の幅に対する割合）", HIKARI::Range(0.01f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(float, startScale, 1.05f, "…現れ始めの大きさ（1 へ縮みながら現れる）", HIKARI::Range(0.5f, 2.0f),
          HIKARI::Step(0.01f))
    FIELD(float, subDelay, 0.6f, "英語の名前が現れ始めるまで (秒。日本語の名前が現れ始めてから)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))
    FIELD(float, subSeconds, 0.9f, "…現れきるまで (秒)", HIKARI::Range(0.05f, 10.0f), HIKARI::Step(0.05f))
    FIELD(float, subRise, 10.0f, "…下から浮き上がる距離 (px)", HIKARI::Range(0.0f, 200.0f), HIKARI::Step(0.5f))
    FIELD(float, driftScale, 0.025f, "出ている間に、ゆっくり大きくなる分（割合）", HIKARI::Range(0.0f, 0.5f),
          HIKARI::Step(0.005f))
    FIELD(float, driftSeconds, 6.0f, "…大きくなりきるまで (秒)", HIKARI::Range(0.1f, 60.0f), HIKARI::Step(0.1f))
    FIELD(float, hideSeconds, 0.5f, "消える時：消えきるまで (秒。消えきってからボスの条が開く)",
          HIKARI::Range(0.05f, 10.0f), HIKARI::Step(0.05f))
    FIELD(float, hideRise, 6.0f, "…消えながら浮き上がる距離 (px)", HIKARI::Range(0.0f, 200.0f), HIKARI::Step(0.5f))

    // 動いている間の状態（保存しない）。
    bool active = false;    // 出ている（消えていく間も含む）
    bool hiding = false;    // 消えていく最中
    float seconds = 0.0f;   // 出始めてからの実時間の秒
    float hideClock = 0.0f; // 消え始めてからの実時間の秒
    int stage = 1;          // 出している名前（1：第一形態、2：第二形態。出始めに決める）
};

} // namespace Project_TD2_2
