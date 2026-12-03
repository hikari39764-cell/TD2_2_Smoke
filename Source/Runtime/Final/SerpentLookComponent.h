#pragma once

#include "HIKARI/Game.h"
#include "SerpentTypes.h"

namespace Project_TD2_2 {

// 見た目がフレームをまたいで持つ分（項目ではない）。
struct SerpentLookState {
    // 確認用の動き（previewMode）で作る大蛇の状態と、その経過秒。
    SerpentState preview{};
    float previewSeconds = 0.0f;
    bool previewStarted = false;
    // 体の模様の向きの基準（頭の所の、軸に直角な向き）。頭が向きを変えても模様がねじれないよう、フレームごとに
    // 前の向きから最小の回転で運ぶ。
    HIKARI::GameProjectFloat3 frameNormal{0.0f, 1.0f, 0.0f};
    // 目を置く時の上の向き（頭が真上・真下を向いた時に前のフレームの向きを使う）。
    HIKARI::GameProjectFloat3 eyeUp{0.0f, 1.0f, 0.0f};
    // 見た目の時間（秒。模様の流れに使う。演出の速さの変化に合わせてゲームの時間で進める）。
    float seconds = 0.0f;
    // 演出の見た目（FinalShowShape）：決まった道筋をたどり始めてからの秒（負はたどっていない）、頭が雲海を破ってからの秒
    // （負は破っていない）と破った所、体が雲海を抜けている間の最後の秒、前のフレームに頭が雲海の下にいたか。
    float scriptSeconds = -1.0f;
    float breachSeconds = -1.0f;
    HIKARI::GameProjectFloat3 breachOrigin{};
    float breachFeedSeconds = 0.0f;
    bool headBelowSea = false;
};

// 第三段階の黒煙の大蛇の見た目。体は、背骨（SerpentState の spine）に沿った煙の管を自前のシェーダー
// （Data/Final/Shaders/SerpentBody.hlsl）で描く。規則（当たり・速さ）は変えない。
struct SerpentLook : HIKARI::Component {
    HIKARI_COMPONENT(SerpentLook, "大蛇の見た目")
    NOTE("第三段階の黒煙の大蛇の体の見た目です。大きさ・速さ・攻撃は「大蛇」の部品（規則）の値で、ここは色・濃さ・"
         "模様・目・雷と霧の塊の見え方だけを決めます。")
    FIELD(bool, lookEnabled, true, "体を描く", HIKARI::Group("体の煙"))
    FIELD(HIKARI::Color3, lookSmokeColor, (HIKARI::Color3{0.022f, 0.023f, 0.028f}),
          "煙の色（暗いほど黒い煙。光が当たった所の明るさになる）")
    FIELD(float, lookDensity, 2.2f, "煙の濃さ（大きいほど向こうが透けない）", HIKARI::Range(0.05f, 8.0f))
    FIELD(float, lookRadiusScale, 1.0f, "体の太さ（規則の太さに掛ける倍率。当たりは変わらない）",
          HIKARI::Range(0.2f, 4.0f))
    FIELD(float, lookErosion, 1.0f, "輪郭の崩れ（0 でつるりとした管。大きいほどもこもこ）", HIKARI::Range(0.0f, 1.6f))
    FIELD(float, lookEdgeHardness, 8.0f, "縁の硬さ（大きいほど縁がはっきり）", HIKARI::Range(0.5f, 12.0f))
    FIELD(float, lookBillowSize, 3.4f, "大きい模様の大きさ (体の半径に対する倍率)", HIKARI::Range(0.5f, 12.0f))
    FIELD(float, lookDetailSize, 1.1f, "細かい模様の大きさ (体の半径に対する倍率)", HIKARI::Range(0.1f, 6.0f))
    FIELD(float, lookDetailAmount, 0.65f, "細かい模様で縁を削る強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookFlowSpeed, 5.0f, "模様が尾へ流れる速さ (m/秒)", HIKARI::Range(-40.0f, 40.0f))
    FIELD(float, lookTwist, 0.045f, "体のまわりのねじれ (rad/m)", HIKARI::Range(-1.0f, 1.0f))
    FIELD(float, lookSpin, 0.5f, "体のまわりを回る速さ (rad/秒)", HIKARI::Range(-6.0f, 6.0f))
    FIELD(int, lookSteps, 12, "体の太さを横切る間に煙を数える回数（多いほど滑らかで重い。近くでは自動で増える）",
          HIKARI::Range(4, 24))
    FIELD(float, lookFormShade, 0.9f, "丸みの陰（0 で平ら。大きいほど、こぶの谷と太陽の反対側が暗い）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookFineShade, 0.6f, "細かいこぶの陰（0 で付けない）", HIKARI::Range(0.0f, 1.0f))

    FIELD(float, lookHeadScale, 1.22f, "頭の太さ（体の太さに対する倍率）", HIKARI::Group("頭と尾"), HIKARI::Range(0.5f, 3.0f))
    FIELD(float, lookHeadLength, 1.5f, "頭の先の丸みの長さ (体の半径に対する倍率)", HIKARI::Range(0.3f, 6.0f))
    FIELD(float, lookNeckLength, 3.0f, "頭から体の太さへ戻る長さ (体の半径に対する倍率)", HIKARI::Range(0.3f, 12.0f))
    FIELD(float, lookTailLength, 26.0f, "尾が細くなる長さ (m)", HIKARI::Range(0.5f, 120.0f))
    FIELD(float, lookPulse, 0.07f, "体の太さの脈（0 で一定）", HIKARI::Range(0.0f, 0.4f))

    FIELD(HIKARI::Color3, lookEyeColor, (HIKARI::Color3{1.0f, 0.3f, 0.05f}), "目の光の色", HIKARI::Group("目"))
    FIELD(float, lookEyeIntensity, 7.0f, "目の光の強さ（画面の白が 1。0 で目を出さない）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, lookEyeSize, 0.085f, "目の細い方の大きさ (頭の半径に対する倍率)", HIKARI::Range(0.02f, 1.0f))
    FIELD(float, lookEyeStretch, 2.6f, "目の細長さ（長い方 ÷ 細い方）", HIKARI::Range(1.0f, 6.0f))
    FIELD(float, lookEyeSlant, 0.5f, "目のつり上がり（0 で水平。大きいほど外側が上がる）", HIKARI::Range(-1.5f, 1.5f))
    FIELD(float, lookEyeForward, 0.35f, "目の位置：頭の中心から前へ (頭の半径に対する倍率)", HIKARI::Range(-2.0f, 2.0f))
    FIELD(float, lookEyeSide, 0.42f, "目の位置：左右へ (頭の半径に対する倍率)", HIKARI::Range(0.0f, 1.5f))
    FIELD(float, lookEyeHeight, 0.3f, "目の位置：上へ (頭の半径に対する倍率)", HIKARI::Range(-1.5f, 1.5f))
    FIELD(float, lookEyeSocket, 0.7f, "目の窪みの広がり（大きいほど、斜めからも目が見える）", HIKARI::Range(0.1f, 2.0f))
    FIELD(float, lookEyeRoar, 1.3f, "吠えた時に目が強く光る分（倍率に足す）", HIKARI::Range(0.0f, 8.0f))

    FIELD(HIKARI::Color3, lookGlowColor, (HIKARI::Color3{0.5f, 0.68f, 1.0f}), "体の中の光（雷）の色",
          HIKARI::Group("体の中の雷"))
    FIELD(float, lookGlowIntensity, 5.0f, "体の中の光の強さ（画面の白が 1）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, lookFlashIdle, 0.05f, "溜めていない時に閃く割合（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookFlashCharged, 0.7f, "雷を溜めきった時に閃く割合（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookFlashRate, 14.0f, "またたく速さ（回/秒）", HIKARI::Range(1.0f, 60.0f))
    FIELD(float, lookGlowSpacing, 9.0f, "閃く所の間隔 (m)", HIKARI::Range(2.0f, 120.0f))
    FIELD(float, lookGlowSpeed, 0.6f, "閃く所が頭へ走る速さ（間隔/秒）", HIKARI::Range(-8.0f, 8.0f))

    FIELD(float, lookSunScale, 1.5f, "太陽の光の受け方（倍率）", HIKARI::Group("光の受け方"), HIKARI::Range(0.0f, 8.0f))
    FIELD(float, lookSkyScale, 0.8f, "空の光の受け方（倍率）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, lookShadow, 1.0f, "自分の影の濃さ（大きいほど太陽の反対側が暗い）", HIKARI::Range(0.0f, 6.0f))
    FIELD(float, lookLocalLight, 1.0f, "雷などの光の受け方（倍率）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, lookFogAmount, 0.1f, "場の霧の掛かり方（0 で掛けない。1 で他の物と同じ。小さいほど遠くでも黒く見える）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookSeaHeight, 3345.0f, "これより下の体を見せない高さ (m。雲海の面)", HIKARI::Range(-100000.0f, 100000.0f))
    FIELD(float, lookSeaFade, 20.0f, "見せない高さの上で薄れていく幅 (m)", HIKARI::Range(0.1f, 400.0f))
    FIELD(float, lookChaseNearFade, 18.0f, "追跡戦：カメラからこの距離より近い煙を薄くする (m。0 で掛けない)",
          HIKARI::Range(0.0f, 120.0f),
          HIKARI::Tip("体のそばを飛ぶ時に、黒い煙が画面を塞がないようにする。この距離で元の濃さ、その 1/4 より近くは"
                      "見えない。入りの演出の間（頭に寄る画がある）は掛けない。"))

    FIELD(HIKARI::Color3, mistColor, (HIKARI::Color3{0.8f, 0.88f, 1.0f}), "霧の塊の色", HIKARI::Group("吐き出す霧の塊"))
    FIELD(float, mistDensity, 1.6f, "霧の塊の濃さ", HIKARI::Range(0.05f, 8.0f))
    FIELD(float, mistRadiusScale, 1.0f, "霧の塊の太さ（規則の半径に掛ける倍率。当たりは変わらない）",
          HIKARI::Range(0.2f, 4.0f))
    FIELD(float, mistTrail, 3.2f, "霧の塊が後ろへ引く尾の長さ (半径に対する倍率)", HIKARI::Range(1.0f, 12.0f))
    FIELD(HIKARI::Color3, mistGlowColor, (HIKARI::Color3{0.4f, 0.9f, 1.0f}), "霧の塊の中の光の色")
    FIELD(float, mistGlowIntensity, 1.6f, "霧の塊の中の光の強さ（画面の白が 1。0 で出さない）", HIKARI::Range(0.0f, 16.0f))
    FIELD(float, mistBurstSeconds, 0.35f, "当たって弾ける時に広がって消える長さ (秒)", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, mistFadeSeconds, 0.6f, "当たらずに薄れて消える長さ (秒)", HIKARI::Range(0.05f, 5.0f))

    FIELD(HIKARI::Color3, boltColor, (HIKARI::Color3{0.6f, 0.76f, 1.0f}), "雷の色", HIKARI::Group("雷"))
    FIELD(float, boltIntensity, 16.0f, "落ちた瞬間の雷の明るさ（画面の白が 1）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, boltWidth, 0.2f, "落ちた瞬間の雷の芯の幅の半分 (m)", HIKARI::Range(0.01f, 2.0f))
    FIELD(float, boltLeaderIntensity, 3.0f, "予兆（先駆けの放電）の明るさ（画面の白が 1）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, boltLeaderWidth, 0.05f, "予兆の芯の幅の半分 (m)", HIKARI::Range(0.005f, 1.0f))
    FIELD(float, boltJag, 0.07f, "雷の折れ曲がりの大きさ（長さに対する割合）", HIKARI::Range(0.0f, 0.4f))
    FIELD(float, boltHalo, 10.0f, "光のにじみの幅（芯の幅の何倍か）", HIKARI::Range(1.0f, 40.0f))
    FIELD(float, boltHaloStrength, 0.35f, "光のにじみの強さ", HIKARI::Range(0.0f, 2.0f))
    FIELD(int, boltBranches, 4, "落ちた瞬間の枝の数", HIKARI::Range(0, 6))

    FIELD(HIKARI::Color3, showTracerColor, (HIKARI::Color3{1.0f, 0.8f, 0.5f}), "最後の一発の光の筋の色",
          HIKARI::Group("入りの演出の見た目"))
    FIELD(float, showTracerIntensity, 14.0f, "光の筋の明るさ（画面の白が 1。0 で出さない）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, showTracerWidth, 0.1f, "光の筋の芯の幅の半分 (m)", HIKARI::Range(0.01f, 1.0f))
    FIELD(float, showTracerLength, 0.45f, "光の筋が後ろへ引く長さ（飛ぶ道のりに対する割合）", HIKARI::Range(0.05f, 1.0f))
    FIELD(HIKARI::Color3, showSplashColor, (HIKARI::Color3{0.92f, 0.93f, 1.0f}), "雲海を破る所の雲のしぶきの色")
    FIELD(float, showSplashDensity, 1.3f, "雲のしぶきの濃さ（0 で出さない）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, showSplashLight, 1.7f, "雲のしぶきの光の受け方（体の煙に対する倍率。大きいほど白い）", HIKARI::Range(0.2f, 6.0f))
    FIELD(float, showSplashRadius, 5.0f, "雲のしぶきの塊の半径 (m)", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, showCrownReach, 120.0f, "破った瞬間に、雲が柱のまわりに噴き上がる長さ (m。崖の縁を越えると島からも見える)",
          HIKARI::Range(2.0f, 200.0f))
    FIELD(float, showCrownSeconds, 2.8f, "破った瞬間の雲が噴き上がって消える長さ (秒)", HIKARI::Range(0.3f, 8.0f))
    FIELD(float, showSplashReach, 24.0f, "その後、根元で湧き続ける雲が噴き上がる長さ (m)", HIKARI::Range(2.0f, 80.0f))
    FIELD(float, showSplashSeconds, 1.9f, "根元で湧く雲の塊 1 つが広がって消える長さ (秒)", HIKARI::Range(0.3f, 6.0f))
    FIELD(float, showArcPeriod, 0.9f, "回っている間に体から放電が走る間隔 (秒。0 で出さない)", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, showArcReach, 20.0f, "体から走る放電の長さ (m)", HIKARI::Range(2.0f, 80.0f))
    FIELD(float, showArcGain, 0.55f, "体から走る放電の太さと明るさ（雷に対する倍率）", HIKARI::Range(0.05f, 2.0f))
    FIELD(int, showRoarBolts, 5, "吠えた時に体から落ちる雷の数（0 で出さない）", HIKARI::Range(0, 6))
    FIELD(float, showRoarReach, 42.0f, "吠えた時の雷の長さ (m)", HIKARI::Range(5.0f, 120.0f))
    FIELD(float, showRoarGain, 0.7f, "吠えた時の雷の太さと明るさ（雷に対する倍率）", HIKARI::Range(0.05f, 2.0f))
    NOTE("入りの演出の間（大蛇が決まった道筋をたどっている間）だけの見た目です。当たりはありません。追跡戦の雷と霧は"
         "上の「雷」「吐き出す霧の塊」で調整します。")

    FIELD(int, previewMode, 0, "確認用の動き（0 無し／1 場の上を回る／2 崖の下から噴き上がる／3 回りながら雷と霧を出す）",
          HIKARI::Group("確認用", false), HIKARI::Range(0, 3))
    FIELD(float, previewSpeed, 24.0f, "確認用の動き：速さ (m/秒)", HIKARI::Range(0.0f, 80.0f))
    FIELD(float, previewRadius, 3.2f, "確認用の動き：体の半径 (m)", HIKARI::Range(0.2f, 20.0f))
    FIELD(float, previewLength, 90.0f, "確認用の動き：体の長さ (m)", HIKARI::Range(2.0f, 140.0f))
    FIELD(float, previewCharge, 0.0f, "確認用の動き：雷を溜めている強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(HIKARI::Vec3, previewCenter, (HIKARI::Vec3{0.0f, 3428.0f, 0.0f}), "確認用の動き：回る中心・噴き上がる所")
    FIELD(float, previewOrbit, 34.0f, "確認用の動き：回る半径 (m)", HIKARI::Range(2.0f, 400.0f))
    NOTE("確認用の動きは、規則の部品が無くても体の見た目を確かめるためのものです。ふだんは 0 にします。")

    SerpentLookState state;
};

} // namespace Project_TD2_2
