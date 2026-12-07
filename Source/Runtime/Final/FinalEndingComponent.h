#pragma once

#include <string>

#include "HIKARI/Game.h"
#include "FinalEndingSettings.h"

namespace Project_TD2_2 {

// 第 3 段階の締めの演出の部品：ボスと同じ物体に付ける（FinalPhase と並べる）。追跡戦で大蛇の頭に近づいた tick に始め、
// 表（Data/Final/ending_tracks.csv・ending_bolts.csv）と演出の資産で、動く舞台の上の一続きの演出を流し、最後に撃破
// にする。進めるのは BossSystem（規則は FinalEndingRules、描画のフレームの分は FinalEndingShow）。無い・切ってある・
// 表や資産が使えない時は、これまでどおり頭に追い付いた所で勝ち。
struct FinalEnding : HIKARI::Component {
    HIKARI_COMPONENT(FinalEnding, "ボスの第 3 段階の締めの演出")
    FIELD(bool, endingEnabled, true, "追跡戦で大蛇の頭に近づいたら、締めの演出を流して勝ちにする",
          HIKARI::Group("第 3 段階の締め（頭に迫る → ひょうたん → 吸い込む）", false))
    NOTE(
        "追跡戦で大蛇の頭に近づくと、演出を始めます。舞台（endingStageObject）は、始めた所から表の速さで進みながら"
        "太陽に対して決めた向きへ回る、動く枠です。演出の資産のカメラはこの舞台に付き、プレイヤー・雲・大蛇の頭・"
        "ひょうたん・雷は、表の舞台の空間の位置に置きます。資産のイベント区間 Ending.Prepare・Ending.Absorb で吸い込みを"
        "始め、Ending.Win（無ければ資産の終わり）で撃破にします。PlayerAnim.<クリップ> はプレイヤーのクリップ、"
        "Focus:・Blur: はレンズの効果です。")
    FIELD(HIKARI::Sequence, endingSequence, {}, "演出の資産（カメラ・イベント区間。空なら演出をせず、ふだんの勝ち方）")
    FIELD(HIKARI::Entity, endingStageObject, {},
          "舞台の物体（コードが描画のフレームごとに置く。資産のカメラはこれに付く。空なら演出をしない）")
    FIELD(float, endingTriggerDistance, 45.0f, "始める距離：プレイヤーの体の中心から大蛇の頭まで (m)",
          HIKARI::Range(5.0f, 200.0f))
    FIELD(float, endingHeroSunAngle, 115.0f,
          "舞台が回って行く向き：太陽の方位からの角度（度。太陽が取れない時は回らない）",
          HIKARI::Range(-180.0f, 180.0f))
    FIELD(std::string, endingTracksFile, "Final/ending_tracks.csv",
          "動きの表（Data/ からの場所。60 Hz、舞台・プレイヤー・大蛇の頭・ひょうたん）")
    FIELD(std::string, endingBoltsFile, "Final/ending_bolts.csv", "雷の表（Data/ からの場所。見た目だけ）")
    FIELD(float, endingBlendPlayerSeconds, 0.8f, "引き継ぎ：プレイヤーを、始めた時の動きの続きから表の位置へ混ぜる秒",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, endingBlendSerpentSeconds, 1.5f, "引き継ぎ：大蛇の頭を、始めた時の動きの続きから表の位置へ混ぜる秒",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, endingBlendSpeedSeconds, 1.2f,
          "引き継ぎ：舞台の速さを、始めた時のプレイヤーの速さから表の速さへなじませる秒（0 で初めから表の速さ）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, endingCameraTakeoverSeconds, 0.9f,
          "引き継ぎ：始まってからこの秒の間は、ゲームのカメラをそのまま走らせる（資産の最初の区間がゲームのカメラから"
          "混ぜる。資産の混ぜの長さより長くする）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, endingCameraTakeoverMaxAngle, 70.0f,
          "引き継ぎ：ゲームのカメラの向きが、舞台の前（大蛇の頭の方）からこの角度より離れている時は、混ぜずに切り替える"
          "（度。横や後ろを見ている所から混ぜると、カメラがプレイヤーを突き抜けて回る）",
          HIKARI::Range(0.0f, 180.0f))
    FIELD(float, endingPlaybackRate, 1.0f, "資産を流す速さ（1 で等速）", HIKARI::Range(0.1f, 4.0f))
    FIELD(float, endingSettleSeconds, 1.4f, "渡し：最後のカメラからゲームのカメラへ混ぜる長さ (秒)",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(bool, endingSkippable, true, "飛ばせる")
    FIELD(std::string, endingSkipAction, "Gameplay.Menu", "飛ばす入力（行動 id）")
    FIELD(
        float, endingBarsAspect, 2.39f, "レンズ：演技の間の上下の黒帯の横縦比（0 で出さない。2.39 が映画の横長）",
        HIKARI::Range(0.0f, 4.0f), HIKARI::Group("締めのレンズ", false),
        HIKARI::Tip("ピントの距離・ぼかしの強さ・動きのぼかしの強い所は、演出の資産のイベント区間（Focus:…・Blur:…）で"
                    "カットごとに決めています。ここは、全体に掛かる倍率と、既定の値です。"))
    FIELD(float, endingBarsFadeSeconds, 0.6f, "レンズ：黒帯が出る・引っ込む長さ (秒)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, endingFocusNearBlurPixels, 9.0f, "レンズ：手前のぼけの大きさ（1080p の画素。資産の強さ 1 の時）",
          HIKARI::Range(0.0f, 64.0f))
    FIELD(float, endingFocusFarBlurPixels, 12.0f, "レンズ：奥のぼけの大きさ（1080p の画素。資産の強さ 1 の時）",
          HIKARI::Range(0.0f, 64.0f))
    FIELD(float, endingFocusRangeShare, 0.18f, "レンズ：はっきり写る奥行き（ピントの距離に対する割合）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, endingFocusNearShare, 0.45f, "レンズ：手前がぼけ切るまでの奥行き（ピントの距離に対する割合）",
          HIKARI::Range(0.01f, 2.0f))
    FIELD(float, endingFocusFarShare, 1.2f, "レンズ：奥がぼけ切るまでの奥行き（ピントの距離に対する割合）",
          HIKARI::Range(0.01f, 8.0f))
    FIELD(float, endingFocusFadeSeconds, 0.25f, "レンズ：ピントの効果が出る・引っ込む長さ (秒)",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, endingMotionBlurShutter, 200.0f, "レンズ：演技の間の動きのぼかし（シャッター角 度。0 で無し）",
          HIKARI::Range(0.0f, 720.0f))
    FIELD(float, endingMotionBlurMaxPixels, 28.0f, "レンズ：動きのぼかしの長さの上限（1080p の画素）",
          HIKARI::Range(0.0f, 128.0f))
    FIELD(float, endingMotionBlurBlendSeconds, 0.12f, "レンズ：動きのぼかしの強さを変える長さ (秒)",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, testEndingAtSeconds, 0.0f,
          "確かめ用：追跡戦に入ってからこの秒で、距離に関係なく締めの演出を始める（0 は使わない）",
          HIKARI::Range(0.0f, 300.0f), HIKARI::Group("確かめ用", false))
    FIELD(int, traceEveryFrames, 0,
          "確かめ用：演技の間、この tick ごとに舞台・プレイヤー・頭の位置を記録へ書く（0 は書かない）",
          HIKARI::Range(0, 600))

    FinalEndingState state;
};

} // namespace Project_TD2_2
