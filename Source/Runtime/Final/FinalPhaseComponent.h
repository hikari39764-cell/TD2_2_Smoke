#pragma once

#include <string>

#include "HIKARI/Game.h"
#include "FinalPhaseSettings.h"

namespace Project_TD2_2 {

// 第 3 段階の入りの演出の部品：ボスと同じ物体に付ける。無い（または finalEnabled を切った）時は、これまでどおり
// 2 本目の条が空になると撃破（勝ち）。進めるのは BossSystem（ボスの tick の中）、規則は FinalPhaseRules、描画の
// フレームの分は FinalPhaseShow・FinalShowCamera。
struct FinalPhase : HIKARI::Component {
    HIKARI_COMPONENT(FinalPhase, "ボスの第 3 段階の入りの演出")
    FIELD(bool, finalEnabled, true, "2 本目の条が空になったら、撃破にせず第 3 段階へ入る（切ると撃破で勝ち）",
          HIKARI::Group("第 3 段階の入り（崖から落ちる → 大蛇 → 筋斗雲）", false))
    NOTE("2 本目の条が空になると、ボスは撃たれてよろめき、最後の一発で崖から落ちて雲の中へ消えます。崖の下から黒い煙の"
         "大蛇が噴き上がって場の上を回り、Final.Fight で入りの演出が終わって、島の外周を回る大蛇との戦いになります"
         "（finalGroundFight）。大蛇の HP を空にすると大蛇は空へ逃げ、Final.Fight から続きの演出を流して、プレイヤーは"
         "筋斗雲を呼んで跳び乗り、追跡戦が始まります。カメラと"
         "拍の時刻は演出の資産（イベント区間 Final.<拍>）、動きはクリップの区間（Anim.<クリップ> がボス、"
         "PlayerAnim.<クリップ> がプレイヤー）が受け持ちます。第 3 段階の間は勝ちになりません。")
    FIELD(bool, finalGroundFight, true,
          "島の上の戦い：入りの演出を Final.Fight で止めて、島の上で大蛇と戦う（大蛇の HP が空になったら、Final.Fight "
          "から続きの演出＝雲を呼んで乗る を流し、追跡戦へ）。切ると、これまでどおり演出の後すぐ追跡戦")
    FIELD(
        float, finalFleeSeconds, 3.0f,
        "島の上の戦い：大蛇の HP が空になってから、続きの演出を始めるまでの秒（大蛇が空へ逃げる。プレイヤーは止める）",
        HIKARI::Range(0.0f, 20.0f))
    FIELD(bool, finalFleeFaceSerpent, true, "島の上の戦い：大蛇が空へ逃げる間、ゲームのカメラを大蛇の頭へ向ける")
    FIELD(HIKARI::Sequence, finalSequence, {},
          "演出の資産（時計・カメラ・イベント区間。空なら演出をせず、すぐ追跡戦へ）")
    FIELD(HIKARI::Entity, finalStageObject, {},
          "舞台の印の物体（ボスが崖の縁に立つ足元。+Z が場の内、−Z が崖の外。空ならボスのいる所）")
    FIELD(std::string, finalStageSlot, "Stage", "資産のバインディング：舞台の印を結ぶ名前")
    FIELD(std::string, finalBossSlot, "Boss", "資産のバインディング：ボスの骨格の体を結ぶ名前")
    FIELD(std::string, finalPlayerSlot, "Player", "資産のバインディング：プレイヤーの模型の物体を結ぶ名前")
    FIELD(std::string, finalSerpentSlot, "Serpent",
          "資産のバインディング：大蛇の物体を結ぶ名前（場面に無ければ結ばない）")
    FIELD(float, finalPlaybackRate, 1.0f, "資産を流す速さ（1 で等速）", HIKARI::Range(0.1f, 4.0f))
    FIELD(float, finalPlayerDistance, 10.0f, "プレイヤーを置く所：舞台の +Z（場の内）へこの距離 (m)",
          HIKARI::Range(2.0f, 60.0f))
    FIELD(float, finalPlayerLift, 0.3f, "…置く高さ（置く所の地面から足元までの m。ここから落ちて地面に立つ）",
          HIKARI::Range(0.0f, 5.0f))
    // イベント区間 Final.Shot・Final.Impact：見た目だけの弾（当たりは数えない）。
    FIELD(float, finalShotChestHeight, 4.2f, "最後の一発：当たる所（ボスの胸）の、舞台の足元からの高さ (m)",
          HIKARI::Range(0.0f, 12.0f))
    // イベント区間 Final.Tip から：舞台の −Z（崖の外）へ投げ出し、重力で落とし、舞台の X 軸回りに後ろへ倒す。
    FIELD(float, finalFallBackSpeed, 4.0f, "落下：崖の外へ投げ出す初めの速さ (m/秒)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, finalFallGravity, 18.0f, "落下：重力 (m/秒²)", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, finalFallTumbleDegrees, 50.0f, "落下：後ろへ倒れる回転の速さ（度/秒。負は前へ）",
          HIKARI::Range(-720.0f, 720.0f))
    FIELD(float, finalFallPivotHeight, 2.0f, "落下：倒れる回転の中心の、足元からの高さ (m)", HIKARI::Range(0.0f, 10.0f))
    // イベント区間 Final.Summon・Final.Mount：筋斗雲（プレイヤーの CloudMount）。
    FIELD(float, finalMountLift, 1.2f, "雲に乗った時に持ち上げる高さ (m。0 でその場の高さのまま)",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, finalMountLiftSeconds, 0.4f, "…持ち上げる長さ (秒)", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, finalSummonFallbackSeconds, 1.5f, "雲が出て来る長さ（資産に Final.Mount が無い時。秒）",
          HIKARI::Range(0.1f, 10.0f))
    FIELD(float, finalCloudFromAhead, 6.0f,
          "雲が飛んで来る道：飛び始めの、前への距離 (m。前＝肩越しのカメラが向いている向き＝大蛇の飛び去った方)",
          HIKARI::Range(-200.0f, 200.0f))
    FIELD(float, finalCloudFromSide, -46.0f, "…右への距離 (m。負で左)", HIKARI::Range(-200.0f, 200.0f))
    FIELD(float, finalCloudFromHeight, 19.0f, "…足元からの高さ (m)", HIKARI::Range(-50.0f, 200.0f))
    FIELD(float, finalCloudBendAhead, 3.0f, "…足元の手前で回り込む所：前への距離 (m)", HIKARI::Range(-50.0f, 50.0f))
    FIELD(float, finalCloudBendSide, -9.0f, "…右への距離 (m。負で左から回り込む)", HIKARI::Range(-50.0f, 50.0f))
    FIELD(float, finalCloudBendHeight, 0.8f, "…足元からの高さ (m)", HIKARI::Range(-10.0f, 50.0f))
    FIELD(float, finalCloudAmount, 1.8f, "飛んで来る間の雲の量の倍率（筋斗雲の「飛んで来る間の雲の量」に掛ける）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, finalCloudTrail, 2.5f, "飛んで来る間の軌跡の帯の明るさの倍率", HIKARI::Range(0.0f, 8.0f))
    FIELD(bool, finalSummonPour, true, "雲をひょうたんから注ぎ出す（切ると、遠くから飛んで来る）",
          HIKARI::Tip("入れると、Final.Summon から Final.Mount までの間、プレイヤーが右手に持ったひょうたんの口から煙が"
                      "流れ落ちて足元に溜まり、終わりにかけて足元で雲が湧きます。口からの煙・足元に溜まる煙・雲の"
                      "湧き方は、プレイヤーの CloudMount の「注ぐ」の項目で決めます。"))
    FIELD(float, finalPourTilt, 0.55f, "注ぐ：ひょうたんの口を下へ傾ける量（0 で水平。1 で斜め 45 度）",
          HIKARI::Range(-2.0f, 4.0f))
    FIELD(float, finalClipBlendOutSeconds, 0.3f, "演出のクリップを外す時に、ふだんの姿へ混ぜる長さ (秒)",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(
        float, finalBarsAspect, 2.39f, "レンズ：演技の間の上下の黒帯の横縦比（0 で出さない。2.39 が映画の横長）",
        HIKARI::Range(0.0f, 4.0f),
        HIKARI::Tip("ピントの距離・ぼかしの強さ・動きのぼかしの強い所は、演出の資産のイベント区間（Focus:…・Blur:…）で"
                    "カットごとに決めています。ここは、全体に掛かる倍率と、既定の値です。"))
    FIELD(float, finalBarsFadeSeconds, 0.6f, "レンズ：黒帯が出る・引っ込む長さ (秒)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, finalFocusNearBlurPixels, 9.0f, "レンズ：手前のぼけの大きさ（1080p の画素。資産の強さ 1 の時）",
          HIKARI::Range(0.0f, 64.0f))
    FIELD(float, finalFocusFarBlurPixels, 12.0f, "レンズ：奥のぼけの大きさ（1080p の画素。資産の強さ 1 の時）",
          HIKARI::Range(0.0f, 64.0f))
    FIELD(float, finalFocusRangeShare, 0.18f, "レンズ：はっきり写る奥行き（ピントの距離に対する割合）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, finalFocusNearShare, 0.45f, "レンズ：手前がぼけ切るまでの奥行き（ピントの距離に対する割合）",
          HIKARI::Range(0.01f, 2.0f))
    FIELD(float, finalFocusFarShare, 1.2f, "レンズ：奥がぼけ切るまでの奥行き（ピントの距離に対する割合）",
          HIKARI::Range(0.01f, 8.0f))
    FIELD(float, finalFocusFadeSeconds, 0.25f, "レンズ：ピントの効果が出る・引っ込む長さ (秒)",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, finalMotionBlurShutter, 200.0f, "レンズ：演技の間の動きのぼかし（シャッター角 度。0 で無し）",
          HIKARI::Range(0.0f, 720.0f))
    FIELD(float, finalMotionBlurMaxPixels, 28.0f, "レンズ：動きのぼかしの長さの上限（1080p の画素）",
          HIKARI::Range(0.0f, 128.0f))
    FIELD(float, finalMotionBlurBlendSeconds, 0.12f, "レンズ：動きのぼかしの強さを変える長さ (秒)",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, finalSettleSeconds, 1.4f, "渡し：最後のカメラからゲーム（騎乗）のカメラへ混ぜる長さ (秒)",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, finalCameraFocusDistance, 30.0f,
          "渡し：大蛇がいない時にゲームのカメラが向いておく所（プレイヤーの前のこの距離 m）",
          HIKARI::Range(1.0f, 300.0f))
    FIELD(bool, finalRefillSmoke, true, "第 3 段階へ入る時に、ひょうたんの霧を満たす（追跡戦を満杯から始める）")
    FIELD(float, finalWinDelaySeconds, 1.2f, "追跡戦：大蛇の頭に追い付いてから、撃破にするまでの秒",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(bool, finalSkippable, true, "飛ばせる")
    FIELD(std::string, finalSkipAction, "Gameplay.Menu", "飛ばす入力（行動 id）")
    FIELD(
        bool, testStartChase, false,
        "確かめ用：第 3 段階に入ったら入りの演出をすぐ飛ばす（島の上の戦いを切っていれば追跡戦から。入り方はふだんどおり 2 本目の条が空になった時）",
        HIKARI::Group("確かめ用", false))
    FIELD(float, testFightWinSeconds, 0.0f,
          "確かめ用：島の上の戦いに入ってからこの秒で、大蛇の HP を空にする（0 は使わない）",
          HIKARI::Range(0.0f, 600.0f))
    FIELD(bool, testStartFinal, false,
          "確かめ用：ボスの登場が始まったら（登場を飛ばすと早い）、1・2 本目の条をすぐ空にして第 3 段階へ入る"
          "（変わり目の演出も飛ばす）")
    FIELD(bool, testPlayerFullHealth, false, "確かめ用：プレイヤーの HP を毎 tick 満たす（倒れない。落ちれば負け）")
    FIELD(bool, testFaceSerpent, false,
          "確かめ用：演出の後も、ゲームのカメラを大蛇の頭へ向け続ける（前へ飛ぶだけで大蛇を追える）")
    FIELD(float, testAbsorbSeconds, 0.0f,
          "確かめ用：追跡戦に入ってからこの秒で、ひょうたんを空へ置いて大蛇を吸い込ませる（0 は使わない）",
          HIKARI::Range(0.0f, 120.0f))
    FIELD(float, testAbsorbScale, 25.0f, "確かめ用：…置くひょうたんの大きさ（倍率）", HIKARI::Range(1.0f, 60.0f))
    FIELD(HIKARI::Vec3, testAbsorbOffset, (HIKARI::Vec3{0.0f, 16.0f, 30.0f}),
          "確かめ用：…口を置く所（尾の先から：横・上・尾の後ろへ m）")

    FinalPhaseState state;
};

} // namespace Project_TD2_2
