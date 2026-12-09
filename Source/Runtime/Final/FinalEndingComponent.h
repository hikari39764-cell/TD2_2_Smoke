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
    FIELD(
        HIKARI::Sound, endingMixSound, {},
        "締めの音（第 3 段階の入りの続き＝雲を呼んで乗る所を流し始めた時から鳴らし、締めの演出の終わりまで続く 1 本の音。"
        "空なら鳴らさない）",
        HIKARI::Group("締めの音", false))
    FIELD(float, endingMixVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(
        float, endingMusicFadeSeconds, 2.0f,
        "締めの音が鳴り始めてから、鳴っている戦いの曲が消えきるまで (秒。締めの音が空なら締めの演出の始めから。0 ですぐ止める)",
        HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, endingMixSkipFadeSeconds, 0.5f, "…続きや締めの演出を飛ばした時、締めの音が消えきるまで (秒)",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Entity, endingStageObject, {},
          "舞台の物体（コードが描画のフレームごとに置く。資産のカメラはこれに付く。空なら演出をしない）")
    FIELD(bool, endingStartWithChase, true,
          "雲に乗って追跡戦が始まった所から、すぐ演出を流す（操作する追跡戦は無い。切ると、頭に近づいた所から流す）",
          HIKARI::Tip("入れている時は、資産の始めの「追い上げ」のカットから流れます（始めのカメラへ切って入る）。表の始めの"
                      "大蛇の頭の所は、続きの演出が終わった時の実際の頭の所に合わせてあります（ずれは、"
                      "endingBlendSerpentSeconds で混ぜます）。"))
    // 始める距離：プレイヤーの体の中心から大蛇の頭まで (m。endingStartWithChase を切っている時だけ)
    static constexpr float endingTriggerDistance = 45.0f;
    // 舞台が回って行く向き：太陽の方位からの角度（度。太陽が取れない時は回らない）
    static constexpr float endingHeroSunAngle = 115.0f;
    FIELD(std::string, endingTracksFile, "Final/ending_tracks.csv",
          "動きの表（Data/ からの場所。60 Hz、舞台・プレイヤー・大蛇の頭・ひょうたん）")
    FIELD(std::string, endingBoltsFile, "Final/ending_bolts.csv", "雷の表（Data/ からの場所。見た目だけ）")
    // 演出の弾：追う区間で大蛇が撃って来る、火と煙の弾（見た目だけ。当たりは無い）。道筋・出る時刻・終わり方は表で決め、
    // 尾の煙は世界に残る（舞台は進んで行くので、残った尾の間を抜けて行く速さが見える）。
    FIELD(std::string, endingShotsFile, "Final/ending_shots.csv",
          "弾の表（Data/ からの場所。見た目だけ。空なら弾を出さない）", HIKARI::Group("演出の弾", false))
    FIELD(HIKARI::VfxAsset, endingShotEffect, {}, "…弾のエフェクト（火の頭と煙の尾。空なら弾を出さない）")
    FIELD(HIKARI::VfxAsset, endingShotBurstEffect, {}, "…弾が弾ける時のエフェクト（空なら出さない）")
    FIELD(float, endingShotScale, 1.0f, "…弾の大きさ（倍率）", HIKARI::Range(0.1f, 10.0f), HIKARI::Step(0.05f))
    FIELD(float, endingShotBurstScale, 1.0f, "…小さく弾ける時の大きさ（倍率）", HIKARI::Range(0.1f, 20.0f),
          HIKARI::Step(0.05f))
    FIELD(float, endingShotBigBurstScale, 2.2f, "…大きく弾ける時の大きさ（倍率）", HIKARI::Range(0.1f, 20.0f),
          HIKARI::Step(0.05f))
    FIELD(float, endingShotTrailSeconds, 4.0f, "…弾が飛び終えた後、尾の煙を残す長さ (秒)", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Step(0.1f))
    // 引き継ぎ：プレイヤーを、始めた時の動きの続きから表の位置へ混ぜる秒
    static constexpr float endingBlendPlayerSeconds = 0.8f;
    // 引き継ぎ：大蛇の頭を、始めた時の動きの続きから表の位置へ混ぜる秒
    static constexpr float endingBlendSerpentSeconds = 1.5f;
    // 引き継ぎ：舞台の速さを、始めた時のプレイヤーの速さから表の速さへなじませる秒（0 で初めから表の速さ）
    static constexpr float endingBlendSpeedSeconds = 1.2f;
    // 引き継ぎ：始まってからこの秒の間は、ゲームのカメラをそのまま走らせる（資産の最初の区間がゲームのカメラから混ぜ
    // る。資産の混ぜの長さより長くする）
    static constexpr float endingCameraTakeoverSeconds = 0.9f;
    // 引き継ぎ：ゲームのカメラの向きが、舞台の前（大蛇の頭の方）からこの角度より離れている時は、
    // 混ぜずに切り替える（度。横や後ろを見ている所から混ぜると、カメラがプレイヤーを突き抜けて回る）
    static constexpr float endingCameraTakeoverMaxAngle = 70.0f;
    static constexpr float endingPlaybackRate = 1.0f;  // 資産を流す速さ（1 で等速）
    static constexpr float endingSettleSeconds = 1.4f; // 渡し：最後のカメラからゲームのカメラへ混ぜる長さ (秒)
    FIELD(bool, endingSkippable, true, "飛ばせる")
    FIELD(std::string, endingSkipAction, "Gameplay.Menu", "飛ばす入力（行動 id）")
    // レンズ：演技の間の上下の黒帯の横縦比（0 で出さない。2.39 が映画の横長）
    // ピントの距離・ぼかしの強さ・動きのぼかしの強い所は、演出の資産のイベント区間（Focus:…・Blur:…）
    // でカットごとに決めています。ここは、全体に掛かる倍率と、既定の値です。
    static constexpr float endingBarsAspect = 2.39f;
    static constexpr float endingBarsFadeSeconds = 0.6f; // レンズ：黒帯が出る・引っ込む長さ (秒)
    // レンズ：手前のぼけの大きさ（1080p の画素。資産の強さ 1 の時）
    static constexpr float endingFocusNearBlurPixels = 9.0f;
    // レンズ：奥のぼけの大きさ（1080p の画素。資産の強さ 1 の時）
    static constexpr float endingFocusFarBlurPixels = 12.0f;
    static constexpr float endingFocusRangeShare = 0.18f; // レンズ：はっきり写る奥行き（ピントの距離に対する割合）
    // レンズ：手前がぼけ切るまでの奥行き（ピントの距離に対する割合）
    static constexpr float endingFocusNearShare = 0.45f;
    static constexpr float endingFocusFarShare = 1.2f; // レンズ：奥がぼけ切るまでの奥行き（ピントの距離に対する割合）
    static constexpr float endingFocusFadeSeconds = 0.25f; // レンズ：ピントの効果が出る・引っ込む長さ (秒)
    // レンズ：演技の間の動きのぼかし（シャッター角 度。0 で無し）
    static constexpr float endingMotionBlurShutter = 200.0f;
    static constexpr float endingMotionBlurMaxPixels = 28.0f;    // レンズ：動きのぼかしの長さの上限（1080p の画素）
    static constexpr float endingMotionBlurBlendSeconds = 0.12f; // レンズ：動きのぼかしの強さを変える長さ (秒)
    // 追い撮りのぶれ：飛ぶ区間（資産のイベント区間 Chase:<強さ>）で、背景だけをカメラの動きから流す（プレイヤーと
    // ひょうたんは流さない）。エンジンの動きのぼかしは骨のある模型を止まった物として流すので、区間の中は Blur:0:0 で切る。
    FIELD(HIKARI::PostProfile, endingChaseProfile, {}, "追い撮りのぶれの効果（ChaseBlur。空なら使わない）",
          HIKARI::Group("追い撮りのぶれ", false))
    FIELD(float, endingChaseShutter, 360.0f, "…シャッター角（度。360 で 1 フレームの動きの分だけ流す）",
          HIKARI::Range(0.0f, 720.0f), HIKARI::Step(5.0f))
    FIELD(float, endingChaseMaxPixels, 40.0f, "…流れの長さの上限（1080p の画素）", HIKARI::Range(0.0f, 200.0f),
          HIKARI::Step(1.0f))
    FIELD(float, endingChaseDeckAltitude, 3382.0f,
          "…雲海の上の面の高さ（世界の y。カメラの下の雲海を、この高さの面として流す。行動の後処理は画面の深さを読めない）",
          HIKARI::Range(-100000.0f, 100000.0f), HIKARI::Step(1.0f))
    FIELD(float, endingChaseAirRadius, 70.0f,
          "…空を流す時にみなす距離 (m。小さいほど強く流れる。0 でカメラの向きの変化だけ)", HIKARI::Range(0.0f, 5000.0f),
          HIKARI::Step(1.0f))
    FIELD(float, endingChaseGuardRadius, 2.2f,
          "…プレイヤーと雲のまわりで流れを弱める球の半径 (m。0 で弱めない。体のすぐ外の雲の煙が流れすぎないように)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, testEndingAtSeconds, 0.0f,
          "確かめ用：追跡戦に入ってからこの秒で、距離に関係なく締めの演出を始める（0 は使わない）",
          HIKARI::Range(0.0f, 300.0f), HIKARI::Group("確かめ用", false))
    FIELD(int, traceEveryFrames, 0,
          "確かめ用：演技の間、この tick ごとに舞台・プレイヤー・頭の位置を記録へ書く（0 は書かない）",
          HIKARI::Range(0, 600))

    FinalEndingState state;
};

} // namespace Project_TD2_2
