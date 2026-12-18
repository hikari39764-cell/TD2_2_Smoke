#pragma once

#include <cstdint>

#include "HIKARI/Game.h"
#include "HIKARI/Project/WorldView.h"
#include "../Player/Feedback.h"
#include "SerpentTypes.h"

namespace Project_TD2_2 {

// 手応えの、描画の側の状態（SerpentStrikeFx が持つ）。
struct SerpentStrikeFeelState {
    // 見た番号（受けた技・かすめた技・大砲の命中）。始めのフレームは、いまの番号を見たことにする。
    bool synced = false;
    uint32_t blowSeen = 0;
    uint32_t nearSeen = 0;
    uint32_t hitSeen = 0;
    // 受けた技の画面の効果：技と、始まってからの秒（負は出していない）、打った所と押された向き（世界）。
    SerpentBlow kind = SerpentBlow::Bite;
    float age = -1.0f;
    HIKARI::GameProjectFloat3 at{};
    HIKARI::GameProjectFloat3 push{0.0f, 0.0f, 1.0f};
    // かすめた時の画面の効果：始まってからの秒（負は出していない）・強さ・所。
    float nearAge = -1.0f;
    float nearPower = 0.0f;
    HIKARI::GameProjectFloat3 nearAt{};
    // カメラの一撃（受けた技）・カメラの一撃（大砲を当てた）・続く地鳴りの時計。
    Feedback::CameraPunch blowPunch{};
    Feedback::CameraPunch cannonPunch{};
    float tremorClock = 0.0f;
    // 中心の、最後に写せた UV。
    float centerU = 0.5f;
    float centerV = 0.5f;
};

// 第 3 段階の島の上の戦いの手応え：大蛇の技を受けた時・かすめた時・大砲を当てた時の、画面・カメラ・コントローラーの振動。
// 大蛇の物体（Serpent・SerpentLook の横）に付ける。技ごとの形（どの効果をどの割合で出すか）はコード（SerpentStrikeFx.cpp の
// ShapeOf）にあり、ここでは強さを決める。時間を止める長さは Serpent の「島の上の戦いの手応え」。
struct SerpentStrikeFeel : HIKARI::Component {
    HIKARI_COMPONENT(SerpentStrikeFeel, "大蛇の戦いの手応え（画面・カメラ・振動）")
    FIELD(HIKARI::PostProfile, strikeProfile, {},
          "技を受けた時の全画面の効果（SerpentStrike のプロファイル。空なら出さない）", HIKARI::Group("全体の強さ"),
          HIKARI::Tip("技ごとに出す物が違います。噛みつき：画が外へ弾け、視界の縁が潰れる。突進：はねられた向きへ画が"
                      "引きずられる。雷：一瞬焼けて、色が抜けて左右に震える。煙火弾：爆ぜた所から風圧の輪が広がり、"
                      "縁が火の色に焼ける。ブレス：縁が火の色でじりじり焼ける。体：横へ弾かれる。プレイヤーのまわりは、"
                      "いつも澄ませておきます（clearRadius）。"))
    FIELD(float, screenScale, 1.0f, "画面の効果（ぼかし・歪み・明暗）の倍率（0 で出さない）", HIKARI::Range(0.0f, 2.0f))
    FIELD(
        float, clearRadius, 0.32f,
        "プレイヤーのまわりの、ぼかさず・暗くしない半径（画面の高さを 1。受けた瞬間も、自分の姿が見えるように。0 で守らない）",
        HIKARI::Range(0.0f, 1.5f))
    FIELD(
        float, frameScale, 0.0f,
        "受けた瞬間に、画を白と黒に割る一枚（1〜3 F）の強さ（ふだんは 0：出すと、受けるたびに画が途切れて見えにくい）",
        HIKARI::Range(0.0f, 1.0f))
    FIELD(float, cameraScale, 1.0f, "カメラの一撃と地鳴りの倍率（0 で出さない。酔いやすい時は下げる）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, rumbleScale, 1.0f, "コントローラーの振動の倍率（0 で出さない）", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, bitePower, 1.0f, "受けた時の強さ：噛みつき（逆吸いの噛みつきも）", HIKARI::Range(0.0f, 2.0f),
          HIKARI::Group("技ごとの強さ"))
    FIELD(float, dashPower, 1.0f, "…突進", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, boltPower, 1.0f, "…雷（落雷・追う雷・地を走る雷）", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, bombPower, 1.0f, "…煙火弾", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, breathPower, 1.0f, "…ブレス（当たり続ける間、繰り返す）", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, bodyPower, 1.0f, "…体に触れた", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, nearScale, 1.0f, "よけた時（すぐそばに叩きつけ・横を突き抜けた）の風圧の強さ",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, cannonPushMeters, 0.45f, "大砲が大蛇に当たった時：カメラが撃った向きへ突っ込む長さ (m)",
          HIKARI::Range(0.0f, 3.0f), HIKARI::Group("大砲を当てた時のカメラと振動"))
    FIELD(float, cannonFovDegrees, 7.0f, "…画角が詰まる量（度。寄ってから、ばねのように戻る）",
          HIKARI::Range(0.0f, 30.0f))
    FIELD(float, cannonRollDegrees, 3.2f, "…画が傾く量（度。撃つたびに左右が入れ替わる）", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, cannonKickDegrees, 2.0f, "…首が跳ね上がる量（度）", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, cannonRattleDegrees, 1.1f, "…細かい震え（度）", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, cannonSeconds, 0.7f, "…収まるまでの秒", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, cannonBodyShare, 0.65f, "…胴に当たった時の割合（頭が 1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, cannonRumbleFrames, 10, "…振動：打った瞬間の強い振動の長さ (F)", HIKARI::Range(0, 120))
    FIELD(int, cannonRumbleTailFrames, 26, "…振動：その後の余韻の長さ (F)", HIKARI::Range(0, 240))
    FIELD(float, tremorDegrees, 0.55f, "続く地鳴り（咆哮を浴びる・突進の体がそばを通る）：画の震えの幅（度）",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Group("続く地鳴り"))
    FIELD(float, tremorFrequency, 11.0f, "…震えの速さ（回/秒）", HIKARI::Range(1.0f, 60.0f))
    FIELD(float, tremorRumble, 0.5f, "…振動の強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))

    SerpentStrikeFeelState state;
};

struct SerpentLook;

// 手応えを毎フレーム出す。SerpentLookLate（大蛇の見た目のシステム）が、規則の番号が進んだのを見て呼ぶ。
class SerpentStrikeFx final {
public:
    // 実時間で進める（止めの間も、画とカメラは動き続ける）。
    static void Step(HIKARI::WorldView& world, const SerpentState* serpent, SerpentLook& look, float unscaledDt);
};

} // namespace Project_TD2_2
