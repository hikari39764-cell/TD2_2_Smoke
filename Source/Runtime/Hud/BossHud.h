#pragma once

#include "HIKARI/Game.h"
#include "HudBar.h"

namespace Project_TD2_2 {

// 戦いの HUD のボスの側：画面の下の中央の HP の条（名前は書かない）と、その右上の、続けて当てた分の数字。条は
// フェーズごとに 1 本で、既定はどのフェーズも灰白の細い条（plainWhite を切ると、フェーズ 2 から火の中身と、外の火の光・
// 火の粉）。1 本目が空になると、同じ所で 2 本目が左から満ちて戻る。初めて出る時は、真ん中から左右へ開いてから中身が満ちる。
// 条の終わり際は、実際の残りより少なく見せる（倒しきる寸前に見えて、まだ続く。lowReal・lowShown）。
struct BossHud : HIKARI::Component {
    HIKARI_COMPONENT(BossHud, "戦いの HUD（ボス）")
    NOTE("画面は 1920 × 1080 の論理ピクセルで置きます（絵は 2 倍の大きさ）。値はゲーム全体の値（Boss.*）から読み、"
         "出すかは戦いの流れとボスの Boss.BarShown で決まります。数字は絵（0〜9 を横に並べた 1 枚）で描きます。")

    FIELD(HIKARI::Texture, wash, {}, "下に敷く墨のにじみ（にじみだけ別の矩形）", HIKARI::Group("条の絵"))
    FIELD(HIKARI::Texture, twoGlow, {}, "フェーズ 2：外の火の光（にじみの下）")
    FIELD(HIKARI::Texture, groove, {}, "空の溝")
    FIELD(HIKARI::Texture, trail, {}, "減った後に残る淡い金")
    FIELD(HIKARI::Texture, fillOne, {}, "フェーズ 1 の中身（灰白）")
    FIELD(HIKARI::Texture, fillTwo, {}, "フェーズ 2 の中身（火）")
    FIELD(HIKARI::Texture, twoEmbers, {}, "フェーズ 2：火の粉")
    FIELD(HIKARI::Texture, frame, {}, "細い枠と両端の小さな菱形（一番上）")
    FIELD(float, barX, 496.0f, "条の画布の左端 (px。にじみ以外の絵が同じ画布)", HIKARI::Range(-500.0f, 1920.0f),
          HIKARI::Step(0.5f), HIKARI::Group("条の置き場所"))
    FIELD(float, barY, 795.0f, "…上端 (px)", HIKARI::Range(-500.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, barWidth, 923.0f, "…幅 (px)", HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, barHeight, 85.0f, "…高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, washX, 497.0f, "にじみの左端 (px)", HIKARI::Range(-500.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, washY, 825.0f, "…上端 (px)", HIKARI::Range(-500.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, washWidth, 923.0f, "…幅 (px)", HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, washHeight, 45.0f, "…高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(bool, plainWhite, true,
          "どのフェーズでも灰白の中身で描く（切ると、フェーズ 2 から火の中身・外の火の光・火の粉を出す）",
          HIKARI::Group("条の見た目"))
    FIELD(float, thickness, 0.85f, "条の太さの倍率（絵を縦に縮める。中身の中心の高さは変えない。1 で絵のまま）",
          HIKARI::Range(0.1f, 2.0f), HIKARI::Step(0.01f))
    FIELD(float, washAlpha, 0.4f, "下に敷く墨のにじみの濃さの倍率（0 で敷かない）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(float, fillStart, 0.02340f, "中身の左端（条の画布の幅に対する割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.0001f))
    FIELD(float, fillEnd, 0.97681f, "中身が満ちた時の右端（同じく割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.0001f))
    FIELD(float, lowReal, 0.3f,
          "終わり際の見せ方：実際の残り（その条の最大に対する割合）がこれを切ると、条を実際より少なく見せる",
          HIKARI::Range(0.01f, 0.99f), HIKARI::Step(0.01f), HIKARI::Group("条の終わり際"),
          HIKARI::Tip("条ごと（フェーズごと）に掛けます。当てた数字は実際の量のままです。"))
    FIELD(float, lowShown, 0.12f,
          "…その時に条に見せる残りの割合（ここから実際の残りが 0 になるまでで空になる。lowReal と同じにすると、"
          "見せ方を変えない）",
          HIKARI::Range(0.0f, 0.99f), HIKARI::Step(0.01f))

    FIELD(HIKARI::Texture, digits, {}, "数字の絵（0〜9 を同じ幅のマスに横に並べた 1 枚）", HIKARI::Group("数字"))
    FIELD(float, digitsRight, 1399.5f, "数字の右端 (px)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, digitsTop, 811.0f, "数字のマスの上端 (px)", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, digitCell, 19.0f, "1 マスの幅 (px)", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(0.5f))
    FIELD(float, digitHeight, 38.5f, "マスの高さ (px)", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(0.5f))
    FIELD(float, digitAdvance, 12.75f, "字の送り（0・2〜9、px）", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(0.05f))
    FIELD(float, digitOneAdvance, 11.0f, "「1」の送り (px)", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(0.05f))
    FIELD(float, damageHoldSeconds, 2.0f, "最後に当ててから数字を消し始めるまで (秒)", HIKARI::Range(0.0f, 30.0f),
          HIKARI::Step(0.1f))
    FIELD(float, damageFadeSeconds, 0.5f, "…消えきるまで (秒。消えたら数え直す)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, damagePop, 0.22f, "当てた瞬間に数字が大きくなる分（割合）", HIKARI::Range(0.0f, 2.0f),
          HIKARI::Step(0.01f))
    FIELD(float, damagePopSeconds, 0.18f, "…元の大きさへ戻るまで (秒)", HIKARI::Range(0.01f, 5.0f), HIKARI::Step(0.01f))

    FIELD(float, revealSeconds, 0.7f, "初めて出る時：枠が真ん中から左右へ開ききるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f), HIKARI::Group("動き"))
    FIELD(float, sweepDelay, 0.3f, "初めて出る時：中身が満ち始めるまで (秒。開き始めてから)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))
    FIELD(float, sweepSeconds, 0.9f, "初めて出る時：中身が左から満ちきるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, showSeconds, 0.3f, "2 度目からの出る時に現れきるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, hideSeconds, 0.6f, "引っ込む時に消えきるまで (秒)", HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))
    FIELD(float, refillSeconds, 1.5f,
          "1 本目が空になった後、2 本目が左から満ちきるまで (秒。Boss.PhaseSeconds で測る。0 で一度に)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f),
          HIKARI::Tip("ボスの変わり目の長さ（phaseShiftFrames）より短くしておきます。"))
    FIELD(float, trailHoldSeconds, 0.6f, "減った後、淡い金の残りを止めておく秒", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.01f))
    FIELD(float, trailShrinkSeconds, 0.5f, "…それから中身まで縮む秒", HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f))
    FIELD(float, emberFlicker, 0.35f, "フェーズ 2 の火の粉のちらつき（0 で一定）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(float, glowBreath, 0.4f, "フェーズ 2 の条の外の火の光がゆっくり薄くなる分（0 で一定）",
          HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.01f))
    FIELD(float, glowBreathRate, 0.4f, "…1 秒に呼吸する回数", HIKARI::Range(0.05f, 5.0f), HIKARI::Step(0.05f))

    // 動いている間の状態（保存しない）。
    HudBarMotion motion;
    // 出ている割合と、初めて出てからの秒（負はまだ出ていない）、揺らぎの時計。
    float shown = 0.0f;
    float introSeconds = -1.0f;
    float clock = 0.0f;
    // 前のフレームのフェーズと HP（フェーズが変わったら条と数字を数え直す）。
    int phaseBefore = 0;
    float healthBefore = 0.0f;
    // 続けて当てた分と、最後に当ててからの秒、当てた瞬間の大きさ（1→0）。
    float damage = 0.0f;
    float damageSeconds = 1000.0f;
    float damageKick = 0.0f;
};

} // namespace Project_TD2_2
