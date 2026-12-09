#pragma once

#include <array>
#include <cstdint>

#include "HIKARI/Game.h"
#include "HudBar.h"

namespace Project_TD2_2 {

// 戦いの HUD のプレイヤーの側：左上の HP・スタミナの条と、左下の横に置いたヒョウタン（中の煙、火弾の間の火、上の縁の
// 回復の残り）。絵は設計稿（Library/Handover/ui_hud の PSD）から切り出した 2 倍の大きさの画像で、まとまり（HP・
// スタミナ・ヒョウタン）ごとに同じ大きさの画布へ描いてある。まとまりの画布を画面のどこに置くか（左上と大きさ）を
// 項目で決め、同じまとまりの絵は全部その矩形に重ねる。条の中身は絵の左から切って表す。
struct PlayerHud : HIKARI::Component {
    HIKARI_COMPONENT(PlayerHud, "戦いの HUD（プレイヤー）")
    NOTE("画面は 1920 × 1080 の論理ピクセルで置きます（絵は 2 倍の大きさで作ってあるので、矩形は絵の半分の大きさ）。"
         "値はゲーム全体の値（Player.*・Gourd.*）から読みます。出す・引っ込めるは戦いの流れが決めます（演出の間と"
         "決着の後は引っ込める）。文字はエンジンで描かず、全部この絵で出します。")

    FIELD(HIKARI::Texture, hpWash, {}, "HP：下に敷く墨のにじみ", HIKARI::Group("HP の絵"))
    FIELD(HIKARI::Texture, hpGroove, {}, "HP：空の溝")
    FIELD(HIKARI::Texture, hpTrail, {}, "HP：減った後に残る淡い金（中身と同じ所で切る）")
    FIELD(HIKARI::Texture, hpFill, {}, "HP：中身")
    FIELD(HIKARI::Texture, hpBurn, {}, "HP：燃えている間、中身に重ねる火の色")
    FIELD(HIKARI::Texture, hpBurnGlow, {}, "HP：燃えている間の外の火の光（にじみの下）")
    FIELD(HIKARI::Texture, hpBurnEmbers, {}, "HP：燃えている間の火の粉")
    FIELD(HIKARI::Texture, hpFrame, {}, "HP：細い枠（一番上）")
    FIELD(float, hpX, 40.0f, "HP の画布の左端 (px)", HIKARI::Range(-500.0f, 1920.0f), HIKARI::Step(0.5f),
          HIKARI::Group("HP の置き場所"))
    FIELD(float, hpY, -5.0f, "…上端 (px)", HIKARI::Range(-500.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, hpWidth, 468.0f, "…幅 (px)", HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, hpHeight, 90.0f, "…高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, hpFillStart, 0.05128f, "中身の左端（画布の幅に対する割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.0001f))
    FIELD(float, hpFillEnd, 0.94872f, "中身が満ちた時の右端（同じく割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.0001f))
    FIELD(float, hpBrightness, 1.3f, "中身の明るさの倍率（絵の色に掛ける。1 で絵のまま。色ごとに 1 で頭打ち）",
          HIKARI::Range(0.5f, 2.0f), HIKARI::Step(0.01f))

    FIELD(HIKARI::Texture, staminaWash, {}, "スタミナ：下に敷く墨のにじみ", HIKARI::Group("スタミナの絵"))
    FIELD(HIKARI::Texture, staminaGroove, {}, "スタミナ：空の溝")
    FIELD(HIKARI::Texture, staminaTrail, {}, "スタミナ：減った後の残り")
    FIELD(HIKARI::Texture, staminaFill, {}, "スタミナ：中身")
    FIELD(HIKARI::Texture, staminaDryFlash, {}, "スタミナ：足りずに撃てなかった時に光る溝（暗い朱）")
    FIELD(float, staminaX, 50.0f, "スタミナの画布の左端 (px)", HIKARI::Range(-500.0f, 1920.0f), HIKARI::Step(0.5f),
          HIKARI::Group("スタミナの置き場所"))
    FIELD(float, staminaY, 67.0f, "…上端 (px)", HIKARI::Range(-500.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, staminaWidth, 368.5f, "…幅 (px)", HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, staminaHeight, 30.0f, "…高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, staminaFillStart, 0.03908f, "中身の左端（画布の幅に対する割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.0001f))
    FIELD(float, staminaFillEnd, 0.96174f, "中身が満ちた時の右端（同じく割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.0001f))
    FIELD(float, staminaBrightness, 1.3f, "中身の明るさの倍率（絵の色に掛ける。1 で絵のまま。色ごとに 1 で頭打ち）",
          HIKARI::Range(0.5f, 2.0f), HIKARI::Step(0.01f))

    FIELD(HIKARI::Texture, gourdWash, {}, "ヒョウタン：下に敷く墨のにじみ", HIKARI::Group("ヒョウタンの絵"))
    FIELD(HIKARI::Texture, gourdFireGlow, {}, "ヒョウタン：火弾の間の外の火の光")
    FIELD(HIKARI::Texture, gourdEmpty, {}, "ヒョウタン：空の内側")
    FIELD(HIKARI::Texture, gourdSmoke, {}, "ヒョウタン：中の煙（左から満ちる）")
    FIELD(HIKARI::Texture, gourdFire, {}, "ヒョウタン：火弾の間、煙の代わりの火")
    FIELD(HIKARI::Texture, gourdFullFlash, {}, "ヒョウタン：満杯で吸おうとした時に内側が白く光る")
    FIELD(HIKARI::Texture, gourdRim, {}, "ヒョウタン：輪郭")
    FIELD(HIKARI::Texture, gourdRimFire, {}, "ヒョウタン：火弾の間の橙の輪郭")
    FIELD(HIKARI::Texture, gourdCork, {}, "ヒョウタン：栓と腰の紐")
    FIELD(HIKARI::Texture, gourdDryFlash, {}, "ヒョウタン：煙が足りずに撃てなかった時に光る輪郭（暗い朱）")
    FIELD(HIKARI::Texture, healOn1, {}, "回復の残り：1 つ目（左下）が残っている", HIKARI::Group("回復の残りの絵"))
    FIELD(HIKARI::Texture, healOff1, {}, "…1 つ目を使った後")
    FIELD(HIKARI::Texture, healOn2, {}, "…2 つ目（左上）が残っている")
    FIELD(HIKARI::Texture, healOff2, {}, "…2 つ目を使った後")
    FIELD(HIKARI::Texture, healOn3, {}, "…3 つ目（右）が残っている")
    FIELD(HIKARI::Texture, healOff3, {}, "…3 つ目を使った後")
    FIELD(float, gourdX, 49.95f, "ヒョウタンの画布の左端 (px。回復の残りも同じ画布)", HIKARI::Range(-500.0f, 1920.0f),
          HIKARI::Step(0.05f), HIKARI::Group("ヒョウタンの置き場所"))
    FIELD(float, gourdY, 858.96f, "…上端 (px)", HIKARI::Range(-500.0f, 1080.0f), HIKARI::Step(0.05f))
    FIELD(float, gourdWidth, 280.5f, "…幅 (px)", HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, gourdHeight, 180.5f, "…高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, gourdFillStart, 0.13631f, "中の煙の左端（画布の幅に対する割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.0001f))
    FIELD(float, gourdFillEnd, 0.74999f, "中の煙が満ちた時の右端（同じく割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.0001f))

    FIELD(HIKARI::Texture, flameImage, {}, "火弾の間、口から横へ噴く火（同じ大きさの絵を横に並べた 1 枚）",
          HIKARI::Group("火弾の火"))
    FIELD(int, flameFrames, 6, "…横に並べた絵の数", HIKARI::Range(1, 64))
    FIELD(float, flameFps, 14.0f, "…1 秒に送る絵の数", HIKARI::Range(0.0f, 60.0f), HIKARI::Step(0.5f))
    FIELD(float, flameX, 272.75f, "…1 枚の左端 (px。絵の左右に透明の余白があり、火の根元は栓の下に隠れる)",
          HIKARI::Range(-500.0f, 1920.0f), HIKARI::Step(0.05f))
    FIELD(float, flameY, 917.21f, "…上端 (px)", HIKARI::Range(-500.0f, 1080.0f), HIKARI::Step(0.05f))
    FIELD(float, flameWidth, 95.5f, "…1 枚の幅（火弾が始まった時の長さ、px）", HIKARI::Range(1.0f, 1920.0f),
          HIKARI::Step(0.5f))
    FIELD(float, flameHeight, 64.0f, "…高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, flameMinLength, 0.3f, "…火弾が切れる直前の長さ（始めの長さに対する割合。残り時間で縮む）",
          HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.01f))
    FIELD(float, flameBurst, 0.25f, "…火弾が始まった瞬間に伸びる分（始めの長さに対する割合）",
          HIKARI::Range(0.0f, 2.0f), HIKARI::Step(0.01f))
    FIELD(float, flameBurstSeconds, 0.3f, "…伸びた分が戻るまで (秒)", HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f))

    FIELD(float, showSeconds, 0.45f, "出る時に現れきるまで (秒)", HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f),
          HIKARI::Group("動き"))
    FIELD(float, hideSeconds, 0.25f, "引っ込む時に消えきるまで (秒)", HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f))
    FIELD(float, showSlide, 24.0f, "出る・引っ込む時に左から滑る距離 (px)", HIKARI::Range(0.0f, 400.0f),
          HIKARI::Step(1.0f))
    FIELD(float, trailHoldSeconds, 0.5f, "HP：減った後、淡い金の残りを止めておく秒", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.01f))
    FIELD(float, trailShrinkSeconds, 0.4f, "HP：…それから中身まで縮む秒", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.01f))
    FIELD(float, healGrowSeconds, 0.6f, "HP：回復で、中身が端から端まで伸びるのにかかる秒（先に淡い金で行き先を出す）",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f))
    FIELD(float, hitShake, 3.0f, "HP：減った瞬間に HP と スタミナが横に揺れる幅 (px。0 で揺れない)",
          HIKARI::Range(0.0f, 30.0f), HIKARI::Step(0.5f))
    FIELD(float, hitShakeSeconds, 0.25f, "HP：…揺れが収まるまで (秒)", HIKARI::Range(0.01f, 5.0f), HIKARI::Step(0.01f))
    FIELD(float, lowHealthRatio, 0.25f, "HP：この割合以下で中身が脈打つ（0 で脈打たない）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(float, lowHealthPulse, 0.35f, "HP：…脈打つ時に薄くなる分", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.01f))
    FIELD(float, lowHealthPulseRate, 1.3f, "HP：…1 秒に脈打つ回数", HIKARI::Range(0.1f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, burnFadeSeconds, 0.2f, "炎上：火の色が付く・消えるまで (秒)", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.01f))
    FIELD(float, burnFlicker, 0.4f, "炎上・火弾：火の粉と火の光のちらつき（0 で一定）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(float, staminaTrailHoldSeconds, 0.25f, "スタミナ：減った後、残りを止めておく秒", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.01f))
    FIELD(float, staminaTrailShrinkSeconds, 0.3f, "スタミナ：…それから中身まで縮む秒", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.01f))
    FIELD(float, dryFlashSeconds, 0.35f, "撃てなかった時の光が消えるまで (秒。0 で光らない)", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.01f))
    FIELD(float, fullFlashSeconds, 0.3f, "満杯で吸おうとした時の光が消えるまで (秒。0 で光らない)",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f))
    FIELD(float, smokeRiseSeconds, 0.35f, "煙が増えた時に、ヒョウタンの端から端まで満ちるのにかかる秒（減る時はすぐ）",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f))
    FIELD(float, fireFadeSeconds, 0.2f, "火弾：煙と火が入れ替わる秒", HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f))
    FIELD(float, healSpentSeconds, 0.6f, "回復を使った時、その印が消えるまで (秒)", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.01f))
    FIELD(float, healLightSeconds, 0.4f, "回復が戻った時、その印が灯るまで (秒)", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.01f))

    // 動いている間の状態（保存しない）。
    HudBarMotion hpMotion;
    HudBarMotion staminaMotion;
    // 出ている割合（0 で隠れている。出る・引っ込むで動く）と、揺らぎ・火の絵の送りに使う時計 (秒)。
    float shown = 0.0f;
    float clock = 0.0f;
    // 炎上・火弾の見た目の濃さ（0〜1）と、火弾が始まった直後の伸び（1→0）。
    float burn = 0.0f;
    float fire = 0.0f;
    float flameKick = 0.0f;
    bool fireShotBefore = false;
    // 描いている煙の割合（負はまだ読んでいない）。
    float smoke = -1.0f;
    // 回復の印ごとの灯り（1 で灯りきり）と、使った瞬間の光（1→0）。
    std::array<float, 3> healLit{};
    std::array<float, 3> healFlash{};
    int healsBefore = -1;
    // 空撃ち：最後に見た数と、それからの秒、足りなかったのがスタミナか（偽なら煙）。
    bool dryFirePrimed = false;
    uint64_t seenDryFires = 0;
    float dryFireSeconds = 1000.0f;
    bool dryFireStamina = false;
};

} // namespace Project_TD2_2
