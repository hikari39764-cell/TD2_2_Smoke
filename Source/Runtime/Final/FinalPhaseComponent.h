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
         "大蛇が噴き上がり、場の上を回って逃げ、プレイヤーは筋斗雲を呼んで跳び乗り、追跡戦が始まります。カメラと"
         "拍の時刻は演出の資産（イベント区間 Final.<拍>）、動きはクリップの区間（Anim.<クリップ> がボス、"
         "PlayerAnim.<クリップ> がプレイヤー）が受け持ちます。第 3 段階の間は勝ちになりません。")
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
    FIELD(bool, finalSummonPour, true, "雲をひょうたんから注ぎ出す（切ると、遠くから飛んで来る）",
          HIKARI::Tip("入れると、Final.Summon から Final.Mount までの間、プレイヤーが右手に持ったひょうたんの口の先で雲が"
                      "少しずつ湧きます。湧き方と口からの霧は、プレイヤーの CloudMount の「注ぐ」の項目で決めます。"))
    FIELD(float, finalPourTilt, 0.55f, "注ぐ：ひょうたんの口を下へ傾ける量（0 で水平。1 で斜め 45 度）",
          HIKARI::Range(-2.0f, 4.0f))
    FIELD(float, finalClipBlendOutSeconds, 0.3f, "演出のクリップを外す時に、ふだんの姿へ混ぜる長さ (秒)",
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
        "確かめ用：第 3 段階に入ったら演出をすぐ飛ばして追跡戦から始める（入り方はふだんどおり 2 本目の条が空になった時）",
        HIKARI::Group("確かめ用", false))
    FIELD(bool, testFaceSerpent, false,
          "確かめ用：演出の後も、ゲームのカメラを大蛇の頭へ向け続ける（前へ飛ぶだけで大蛇を追える）")

    FinalPhaseState state;
};

} // namespace Project_TD2_2
