#pragma once

#include <string>

#include "HIKARI/Game.h"
#include "OpeningState.h"

namespace Project_TD2_2 {

// 開幕の演出の部品：場面の中の独り立ちの物体に付ける。タイトルの「はじめる」から場面に入った時（確かめ用に、直接
// 流した時も）、場面の最初のフレームから画面を覆い、表（Data/Opening/opening_tracks.csv）と演出の資産で、止まった
// 舞台の上の一続きの演出を流し、ゲームのカメラへ渡す。プレイヤーの当たりの体は出てくる所から動かさず、模型だけを
// 表の姿に置く。進めるのは GameLoop.cpp の OpeningLoop（規則は OpeningRules、描画のフレームの分は OpeningShow）。
// チュートリアルを終えた・島を渡った後のやり直し、2 度目は流さない。
struct Opening : HIKARI::Component {
    HIKARI_COMPONENT(Opening, "開幕の演出")
    FIELD(bool, playWithoutTitle, false, "タイトルを通らずに場面を直接流した時も流す（確かめ用）",
          HIKARI::Group("開幕の演出"))
    NOTE("舞台（stageObject）は、演出を始めた時のプレイヤーの体の中心に、プレイヤーの向きで置き、その後は動かしません。"
         "演出の資産のカメラはこの舞台に付けます。表のプレイヤーの位置・回りは舞台の空間です。資産のイベント区間："
         "PlayerAnim.<クリップ>（@始め-終わり、*回数も書けます）、Speed:<量>、Opening.FogEnd・Opening.Punch・"
         "Opening.Land、Focus:・Blur:（レンズ）。")
    FIELD(HIKARI::Sequence, sequence, {}, "演出の資産（カメラ・イベント区間。空なら演出をしない）")
    FIELD(HIKARI::Entity, stageObject, {}, "舞台の物体（始めた時に置く。資産のカメラはこれに付く。空なら演出をしない）")
    FIELD(std::string, tracksFile, "Opening/opening_tracks.csv",
          "動きの表（Data/ からの場所。60 Hz、t,px,py,pz,qx,qy,qz,qw。舞台の空間のプレイヤーの体の中心と回り）")
    FIELD(float, playbackRate, 1.0f, "資産を流す速さ（1 で等速）", HIKARI::Range(0.1f, 4.0f))
    FIELD(float, settleSeconds, 0.9f, "渡し：最後のカメラからゲームのカメラへ混ぜる長さ (秒)",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(bool, skippable, true, "飛ばせる")
    FIELD(std::string, skipAction, "Gameplay.Menu", "飛ばす入力（行動 id）")

    FIELD(HIKARI::Color, coverColor, (HIKARI::Color{0.92f, 0.90f, 0.87f, 1.0f}),
          "覆い：場面の始めに画面を覆う色（タイトルの leaveColor と同じにする）", HIKARI::Group("覆い", false))
    FIELD(float, coverHoldSeconds, 0.5f, "覆い：演出を始めてから覆ったままにする長さ (秒)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, coverFadeSeconds, 1.2f, "覆い：その後、消えるまでの長さ (秒)", HIKARI::Range(0.0f, 10.0f))

    FIELD(HIKARI::VfxAsset, fogEffect, {}, "霧の塊の効果（流体。演出を始めた時に出す。空なら出さない）",
          HIKARI::Group("霧の塊と突き破り", false))
    FIELD(HIKARI::Vec3, fogOffset, (HIKARI::Vec3{0.0f, 0.0f, 0.0f}), "霧の塊を置く所（舞台の空間 m）")
    FIELD(HIKARI::Vec3, fogEulerDegrees, (HIKARI::Vec3{0.0f, 0.0f, 0.0f}),
          "霧の塊の回り（舞台の空間。度。x が前後の傾き、y が向き、z が横の傾きで、向き → 前後 → 横の順に掛ける）")
    FIELD(int, fogChannel, 4, "霧の塊の流体の通り道（0 が場の霧、1〜7。効果の資産の流体域の channel と同じにする）",
          HIKARI::Range(0, 7))
    FIELD(float, punchAhead, 2.0f, "突き破り：プレイヤーの模型から、動く向きの前へずらす所 (m)",
          HIKARI::Range(0.0f, 50.0f))
    FIELD(float, punchAbsorb, 80.0f, "突き破り：霧を消す強さ（1 秒あたりの割合。0 で消さない）",
          HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, punchAbsorbRadius, 5.0f, "突き破り：霧を消す範囲の半径 (m)", HIKARI::Range(0.1f, 100.0f))
    FIELD(float, punchPush, 14.0f, "突き破り：霧を外へ押し出す速さ (m/秒。0 で押さない)", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, punchPushRadius, 7.0f, "突き破り：押し出す範囲の半径 (m)", HIKARI::Range(0.1f, 100.0f))
    // 霧を抜ける所（資産の区間 Opening.Burst の間）：区間の始めに模型がいた所で、霧を大きく消し、外へ押し広げる。
    // 霧の塊は、ここまで向こうが見えない濃さにしてある：穴が開いて、初めて島が見える。
    FIELD(float, burstAbsorb, 40.0f, "抜ける所：霧を消す強さ（1 秒あたりの割合。0 で消さない）",
          HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, burstAbsorbRadius, 13.0f, "抜ける所：霧を消す範囲の半径 (m)", HIKARI::Range(0.1f, 100.0f))
    FIELD(float, burstPush, 32.0f, "抜ける所：霧を外へ押し広げる速さ (m/秒。0 で押さない)", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, burstPushRadius, 20.0f, "抜ける所：押し広げる範囲の半径 (m)", HIKARI::Range(0.1f, 100.0f))

    FIELD(HIKARI::VfxAsset, landEffect, {}, "着地：足元に 1 度出す効果（空なら出さない）", HIKARI::Group("着地", false))
    FIELD(int, landFogChannel, 0, "着地：押す流体の通り道（0 が場の霧、1〜7）", HIKARI::Range(0, 7))
    FIELD(float, landPush, 6.0f, "着地：足元の霧を外へ押す速さ (m/秒。0 で押さない)", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, landPushRadius, 5.0f, "着地：押す範囲の半径 (m)", HIKARI::Range(0.1f, 100.0f))

    FIELD(HIKARI::PostProfile, speedProfile, {},
          "速さの線の効果のプロファイル（筋斗雲と同じ FlightSpeed。空なら出さない）", HIKARI::Group("速さの線", false),
          HIKARI::Tip("資産のイベント区間 Speed:<量>（0〜1）の間だけ出します。区間の外は 0。"))
    FIELD(float, speedBlendSeconds, 0.2f, "速さの線の量を変える長さ (秒。実時間)", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, speedCenterLimit, 1.4f,
          "速さの線の流れの中心（模型の動く向き）を置ける、画面の中心からの限度（画面の端が 1）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, speedGuardRadius, 1.5f, "速さの線を掛けない、プレイヤーの模型の回りの球の半径 (m。0 で守らない)",
          HIKARI::Range(0.0f, 10.0f))

    FIELD(
        float, barsAspect, 2.39f, "レンズ：演技の間の上下の黒帯の横縦比（0 で出さない。2.39 が映画の横長）",
        HIKARI::Range(0.0f, 4.0f), HIKARI::Group("レンズ", false),
        HIKARI::Tip("ピントの距離・ぼかしの強さ・動きのぼかしの強い所は、演出の資産のイベント区間（Focus:…・Blur:…）で"
                    "カットごとに決めます。ここは、全体に掛かる倍率と、既定の値です。"))
    FIELD(float, barsFadeSeconds, 0.6f, "レンズ：黒帯が出る・引っ込む長さ (秒)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, focusNearBlurPixels, 9.0f, "レンズ：手前のぼけの大きさ（1080p の画素。資産の強さ 1 の時）",
          HIKARI::Range(0.0f, 64.0f))
    FIELD(float, focusFarBlurPixels, 12.0f, "レンズ：奥のぼけの大きさ（1080p の画素。資産の強さ 1 の時）",
          HIKARI::Range(0.0f, 64.0f))
    FIELD(float, focusRangeShare, 0.18f, "レンズ：はっきり写る奥行き（ピントの距離に対する割合）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, focusNearShare, 0.45f, "レンズ：手前がぼけ切るまでの奥行き（ピントの距離に対する割合）",
          HIKARI::Range(0.01f, 2.0f))
    FIELD(float, focusFarShare, 1.2f, "レンズ：奥がぼけ切るまでの奥行き（ピントの距離に対する割合）",
          HIKARI::Range(0.01f, 8.0f))
    FIELD(float, focusFadeSeconds, 0.25f, "レンズ：ピントの効果が出る・引っ込む長さ (秒)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, motionBlurShutter, 200.0f, "レンズ：演技の間の動きのぼかし（シャッター角 度。0 で無し）",
          HIKARI::Range(0.0f, 720.0f))
    FIELD(float, motionBlurMaxPixels, 28.0f, "レンズ：動きのぼかしの長さの上限（1080p の画素）",
          HIKARI::Range(0.0f, 128.0f))
    FIELD(float, motionBlurBlendSeconds, 0.12f, "レンズ：動きのぼかしの強さを変える長さ (秒)",
          HIKARI::Range(0.0f, 2.0f))

    FIELD(int, traceEveryFrames, 0,
          "確かめ用：演技の間、この tick ごとに時刻とプレイヤーの模型の位置を記録へ書く（0 は書かない）",
          HIKARI::Range(0, 600), HIKARI::Group("確かめ用", false))

    // 場面の最初のフレームより前に、この場面で流すかを決める（覆いを最初のフレームから描くため）。
    void OnStart() override;

    OpeningState state;
};

} // namespace Project_TD2_2
