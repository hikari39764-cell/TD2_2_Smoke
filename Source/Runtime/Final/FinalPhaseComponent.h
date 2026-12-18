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
    // 島の上の戦い：大蛇の HP が空になってから、続きの演出（輪を振りほどいて太陽へ昇る）
    // を始めるまでの秒（止めの一撃の止まりを含む。大蛇はのけぞって空へ向かい始める。プレイヤーは止める）
    static constexpr float finalFleeSeconds = 0.6f;
    FIELD(bool, finalFleeFaceSerpent, true, "島の上の戦い：大蛇が空へ逃げる間、ゲームのカメラを大蛇の頭へ向ける")
    FIELD(int, finalFinisherStopFrames, 14,
          "止めの一撃（大蛇の HP を空にした命中）：止める長さ (F。0 で止めない。頭への命中のいつもの止まりより長く)",
          HIKARI::Range(0, 60))
    FIELD(float, finalFinisherMonoSeconds, 0.05f,
          "…白黒の閃きの長さ（実時間の秒：反転 → 白黒 → 色へ戻る。0 で出さない。効果の資産はボスの白黒の閃き）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, finalFinisherShake, 1.0f, "…カメラの揺れの強さ（0〜1。0 で揺らさない）", HIKARI::Range(0.0f, 1.0f))
    FIELD(HIKARI::Sequence, finalSequence, {},
          "演出の資産（時計・カメラ・イベント区間。空なら演出をせず、すぐ追跡戦へ）")
    FIELD(HIKARI::Entity, finalStageObject, {},
          "舞台の印の物体（ボスが崖の縁に立つ足元。+Z が場の内、−Z が崖の外。空ならボスのいる所）")
    FIELD(std::string, finalStageSlot, "Stage", "資産のバインディング：舞台の印を結ぶ名前")
    FIELD(std::string, finalBossSlot, "Boss", "資産のバインディング：ボスの骨格の体を結ぶ名前")
    FIELD(std::string, finalPlayerSlot, "Player", "資産のバインディング：プレイヤーの模型の物体を結ぶ名前")
    FIELD(std::string, finalSerpentSlot, "Serpent",
          "資産のバインディング：大蛇の物体を結ぶ名前（場面に無ければ結ばない）")
    static constexpr float finalPlaybackRate = 1.0f;    // 資産を流す速さ（1 で等速）
    static constexpr float finalPlayerDistance = 10.0f; // プレイヤーを置く所：舞台の +Z（場の内）へこの距離 (m)
    // …置く高さ（置く所の地面から足元までの m。ここから落ちて地面に立つ）
    static constexpr float finalPlayerLift = 0.3f;
    // イベント区間 Final.Shot・Final.Impact：見た目だけの弾（当たりは数えない）。
    static constexpr float finalShotChestHeight = 4.2f; // 最後の一発：当たる所（ボスの胸）の、舞台の足元からの高さ (m)
    // イベント区間 Final.Tip から：舞台の −Z（崖の外）へ投げ出し、重力で落とし、舞台の X 軸回りに後ろへ倒す。
    static constexpr float finalFallBackSpeed = 4.0f;      // 落下：崖の外へ投げ出す初めの速さ (m/秒)
    static constexpr float finalFallGravity = 18.0f;       // 落下：重力 (m/秒²)
    static constexpr float finalFallTumbleDegrees = 50.0f; // 落下：後ろへ倒れる回転の速さ（度/秒。負は前へ）
    static constexpr float finalFallPivotHeight = 2.0f;    // 落下：倒れる回転の中心の、足元からの高さ (m)
    // イベント区間 Final.Summon・Final.Mount：筋斗雲（プレイヤーの CloudMount）。
    static constexpr float finalMountLift = 1.2f;        // 雲に乗った時に持ち上げる高さ (m。0 でその場の高さのまま)
    static constexpr float finalMountLiftSeconds = 0.4f; // …持ち上げる長さ (秒)
    static constexpr float finalSummonFallbackSeconds = 1.5f; // 雲が出て来る長さ（資産に Final.Mount が無い時。秒）
    // 雲が飛んで来る道：飛び始めの、前への距離 (m。前＝肩越しのカメラが向いている向き＝大蛇の飛び去った方)
    static constexpr float finalCloudFromAhead = 6.0f;
    static constexpr float finalCloudFromSide = -46.0f;  // …右への距離 (m。負で左)
    static constexpr float finalCloudFromHeight = 19.0f; // …足元からの高さ (m)
    static constexpr float finalCloudBendAhead = 3.0f;   // …足元の手前で回り込む所：前への距離 (m)
    static constexpr float finalCloudBendSide = -9.0f;   // …右への距離 (m。負で左から回り込む)
    static constexpr float finalCloudBendHeight = 0.8f;  // …足元からの高さ (m)
    // 飛んで来る間の雲の量の倍率（筋斗雲の「飛んで来る間の雲の量」に掛ける）
    static constexpr float finalCloudAmount = 1.8f;
    static constexpr float finalCloudTrail = 2.5f; // 飛んで来る間の軌跡の帯の明るさの倍率
    FIELD(bool, finalSummonPour, true, "雲をひょうたんから注ぎ出す（切ると、遠くから飛んで来る）",
          HIKARI::Tip("入れると、Final.Summon から Final.Mount までの間、プレイヤーが右手に持ったひょうたんの口から煙が"
                      "流れ落ちて足元に溜まり、終わりにかけて足元で雲が湧きます。口からの煙・足元に溜まる煙・雲の"
                      "湧き方は、プレイヤーの CloudMount の「注ぐ」の項目で決めます。"))
    static constexpr float finalPourTilt = 0.55f; // 注ぐ：ひょうたんの口を下へ傾ける量（0 で水平。1 で斜め 45 度）
    static constexpr float finalClipBlendOutSeconds = 0.3f; // 演出のクリップを外す時に、ふだんの姿へ混ぜる長さ (秒)
    // レンズ：演技の間の上下の黒帯の横縦比（0 で出さない。2.39 が映画の横長）
    // ピントの距離・ぼかしの強さ・動きのぼかしの強い所は、演出の資産のイベント区間（Focus:…・Blur:…）
    // でカットごとに決めています。ここは、全体に掛かる倍率と、既定の値です。
    static constexpr float finalBarsAspect = 2.39f;
    static constexpr float finalBarsFadeSeconds = 0.6f; // レンズ：黒帯が出る・引っ込む長さ (秒)
    // レンズ：手前のぼけの大きさ（1080p の画素。資産の強さ 1 の時）
    static constexpr float finalFocusNearBlurPixels = 9.0f;
    // レンズ：奥のぼけの大きさ（1080p の画素。資産の強さ 1 の時）
    static constexpr float finalFocusFarBlurPixels = 12.0f;
    static constexpr float finalFocusRangeShare = 0.18f; // レンズ：はっきり写る奥行き（ピントの距離に対する割合）
    // レンズ：手前がぼけ切るまでの奥行き（ピントの距離に対する割合）
    static constexpr float finalFocusNearShare = 0.45f;
    static constexpr float finalFocusFarShare = 1.2f; // レンズ：奥がぼけ切るまでの奥行き（ピントの距離に対する割合）
    static constexpr float finalFocusFadeSeconds = 0.25f; // レンズ：ピントの効果が出る・引っ込む長さ (秒)
    // レンズ：演技の間の動きのぼかし（シャッター角 度。0 で無し）
    static constexpr float finalMotionBlurShutter = 200.0f;
    static constexpr float finalMotionBlurMaxPixels = 28.0f;    // レンズ：動きのぼかしの長さの上限（1080p の画素）
    static constexpr float finalMotionBlurBlendSeconds = 0.12f; // レンズ：動きのぼかしの強さを変える長さ (秒)
    static constexpr float finalSettleSeconds = 1.4f; // 渡し：最後のカメラからゲーム（騎乗）のカメラへ混ぜる長さ (秒)
    FIELD(float, finalFightSettleSeconds, 0.7f,
          "渡し：入りの演出の最後（大蛇と向き合う）から、島の上の戦いのカメラへ混ぜる長さ (秒)", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Tip("入りの最後のカットは、大蛇の頭をロックした時の構図（人が下、頭が上）に合わせてあるので、短く混ぜても"
                      "継ぎ目が見えません。"))
    FIELD(bool, finalAwakenShot, true,
          "島の上の戦いの間、ひょうたんの砲撃を「目覚めた砲撃」にする（遠くまで届いて頭を追う、溜めの長い重い弾）",
          HIKARI::Tip("中身（溜めの長さ・煙の消費・射程・速さ・エフェクト）は、ひょうたんの GourdShot の「最終段階：目覚めた"
                      "ひょうたんの砲撃」の項目です。"))
    FIELD(float, finalBoltShake, 1.0f,
          "入りの演出：回っている間の 2 度目の雷（拍 Final.Bolt）が落ちた瞬間の、カメラの揺れの強さ（0〜1。0 で揺らさない）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("1 にすると、画角が一瞬広がり、コントローラーも振動します（揺れの幅と長さは Boss の「手応え」の項目）。"))
    FIELD(
        bool, finalBlastEnabled, true,
        "渡し：入りの最後に、にらんだ大蛇が吠えてプレイヤーを吹き飛ばし、ひょうたんが目覚めてから、場の真ん中で戦いを始める"
        "（島の上の戦いの入りだけ）",
        HIKARI::Tip(
            "にらむカットのまま吠え（画面が頭から外へ流れる）、プレイヤーがその場から飛ばされた所で切って、内の低い所の長い"
            "レンズで、こちらへ飛んで来るプレイヤーと、その向こうに大きく吠える頭を見せます。目覚めの近い画へ切る間に、"
            "場の真ん中へ置き直します（場の火と霧の域は島の真ん中にしか無い）。切ると、崖の縁のまま"
            "finalFightSettleSeconds で渡します。演出を飛ばした時は、最後まで見た時と同じ所へ置きます。"))
    FIELD(
        bool, finalSkipKeepsBlast, true,
        "…入りの演出を飛ばした時・第 3 形態からやり直した時も、にらむ所の手前から流して、咆哮の吹き飛ばしと目覚めのカットを見せる（もう一度の長押しか、押し続けると、戦いの始めまで飛ばす）")
    FIELD(float, finalSkipLeadSeconds, 1.6f, "…その時、にらむ拍の何秒前から流すか（大蛇の煙がそろう間）",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, finalBlastCutSeconds, 0.6f, "…吠えてから、吹き飛ぶカットへ切るまでの秒（にらむカットのまま）",
          HIKARI::Range(0.05f, 3.0f))
    FIELD(float, finalBlastShotSeconds, 0.8f,
          "…吹き飛ぶカットを見せる秒（飛んで、倒れるまで。崖の縁は草が高く、倒れた後は隠れる）",
          HIKARI::Range(0.1f, 5.0f))
    FIELD(float, finalBlastBlendSeconds, 0.6f, "…そのあと、ゲームのカメラへ混ぜる秒", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, finalBlastLandMeters, 10.0f, "…戦いを始める所：場の真ん中から、元いた側へこの距離 (m)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, finalBlastKnockMeters, 13.0f, "…吹き飛ぶ長さ (m。いま立っている所から、場の真ん中の方へ)",
          HIKARI::Range(2.0f, 40.0f))
    FIELD(float, finalBlastLandShake, 0.45f, "…地面に叩きつけられた瞬間の揺れの強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, finalFaceOffMeters, 46.0f,
          "…目覚めのカットで、大蛇の頭が向き合う所：戦いを始める所から、外へこの距離 (m)", HIKARI::Range(10.0f, 120.0f))
    FIELD(float, finalFaceOffHeight, 13.5f, "……その高さ (m。戦いを始める所の地面から)", HIKARI::Range(0.0f, 80.0f))
    FIELD(float, finalBlastShake, 0.8f, "…吠えた瞬間の揺れの強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))
    // 演出の資産は Final.Fight で止まり、資産の音もそこで切れるので、吹き飛ばす咆哮の声はここで鳴らす。
    FIELD(HIKARI::Sound, finalBlastRoarSound, {}, "…吠えた声（空なら鳴らさない）",
          HIKARI::Tip("演出の音として鳴らします（演出の間は止まる戦いの効果音とは別）。入りの咆哮のカット（14.25 秒）の"
                      "声は、演出の資産の音のトラックにあります。"))
    FIELD(float, finalBlastRoarVolume, 1.0f, "…その大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(float, finalBlastRoarFadeSeconds, 0.8f, "…目覚めのカットへ切るまでに声を消していく秒（0 で切る所で止める）",
          HIKARI::Range(0.0f, 3.0f), HIKARI::Tip("目覚めのカットが無い時は、声の終わりまで鳴らします。"))
    FIELD(int, finalBlastFlyFrames, 54, "…吹き飛びの長さ (F。飛んで、着いて、転がって止まるまで)", HIKARI::Range(8, 240))
    FIELD(float, finalBlastFlyHeight, 2.2f, "…吹き飛びの放物線の高さ (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, finalBlastFlyEase, 1.35f, "…吹き飛びの速さの寄り方（1 で等速。大きいほど、出だしが速く終わりが遅い）", HIKARI::Range(1.0f, 4.0f))
    FIELD(float, finalBlastCameraBack, 8.5f, "…吹き飛ぶカットのカメラ：着く所から、さらに内へ下がる距離 (m)",
          HIKARI::Range(1.0f, 60.0f))
    FIELD(float, finalBlastCameraSide, 2.4f,
          "…横へずらす距離 (m。大きいほど、手前のプレイヤーと奥の頭が左右に離れて写る)", HIKARI::Range(-30.0f, 30.0f))
    FIELD(float, finalBlastCameraHeight, 3.4f, "…地面からの高さ (m。低いほど見上げるが、低すぎると草と霧に埋まる)",
          HIKARI::Range(0.2f, 20.0f))
    FIELD(float, finalBlastCameraHeadShare, 0.52f, "…見る向きを、プレイヤーから大蛇の頭へ寄せる割合（0〜1）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, finalBlastCameraAimSeconds, 0.14f, "…見る向きが追う遅れ (秒)", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, finalBlastCameraFov, 30.0f, "…縦の画角 (度。狭いほど、奥の大蛇が大きく迫る)",
          HIKARI::Range(10.0f, 100.0f))
    FIELD(
        float, finalAwakenShotSeconds, 3.5f,
        "渡し：吹き飛ぶカットの後に、ひょうたんの目覚めのカットを見せる秒（0 で見せない。吹き飛ばす時だけ）",
        HIKARI::Range(0.0f, 8.0f),
        HIKARI::Tip(
            "仮面の寄りから入り、構えたひょうたんへ切ると、まわりが暗く沈みながら口へ光が集まり（まわりの物も照らす）、"
            "finalAwakenIgniteSeconds の所で口から屈折の輪と閃きが広がって、目覚めた砲撃になります。同時に、プレイヤーの"
            "後ろの離れた低い所へ切り、ひょうたんの光の向こうで見据える大蛇と向き合う画で終わって、ゲームのカメラへ混ぜます。"
            "画の効果は GourdShot の awakenFx の項目と、効果の資産 GourdAwaken で調整します。"))
    FIELD(float, finalAwakenFaceSeconds, 0.6f, "…始めに、仮面の寄りを見せる秒（0 で見せない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, finalAwakenFaceHeight, 0.98f, "……仮面の高さ（体の中心から。m）", HIKARI::Range(0.0f, 4.0f))
    FIELD(float, finalAwakenFaceFront, 1.9f, "……カメラを、仮面の前へ離す距離 (m)", HIKARI::Range(0.3f, 10.0f))
    FIELD(float, finalAwakenFaceSide, 0.75f, "……横へずらす距離 (m。正はプレイヤーの右)", HIKARI::Range(-5.0f, 5.0f))
    FIELD(float, finalAwakenFaceFov, 27.0f, "……縦の画角 (度)", HIKARI::Range(5.0f, 100.0f))
    FIELD(float, finalAwakenHush, 0.9f, "…光が集まる間、まわりを暗く沈める強さ（0〜1。目覚めた瞬間に戻る）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(HIKARI::Entity, finalAwakenLightObject, {}, "…ひょうたんの口に置く灯（点光の物体。空なら照らさない）")
    FIELD(HIKARI::Color3, finalAwakenLightColor, (HIKARI::Color3{0.28f, 0.86f, 1.0f}), "……その色")
    FIELD(float, finalAwakenLightIntensity, 5.0f, "……その明るさ（場面の光に対する倍率。光が集まり切った時）",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(float, finalAwakenLightBurst, 4.0f, "……目覚めた瞬間に、その何倍まで明るくするか", HIKARI::Range(1.0f, 20.0f))
    FIELD(float, finalAwakenIgniteSeconds, 1.75f, "…カットの中で、目覚める（輪と閃きが広がる）時刻 (秒)",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, finalAwakenBlendSeconds, 0.7f,
          "…カットの後、ゲームのカメラへ混ぜる秒（どちらもプレイヤーの後ろから見るので、寄って"
          "行くように見える）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, finalAwakenGather, 1.6f, "…目覚めるまで、口へ吸い込む強さ（画の寄りと、霧の筋）", HIKARI::Range(0.0f, 4.0f))
    FIELD(float, finalAwakenShake, 0.85f, "…目覚めた瞬間の揺れの強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, finalAwakenStopFrames, 6, "…目覚めた瞬間に止める長さ (F。0 で止めない)", HIKARI::Range(0, 30))
    FIELD(
        bool, finalAwakenHeroShot, true,
        "…目覚めた瞬間に、プレイヤーの後ろの離れた低い所から、ひょうたんの光の向こうで見据える大蛇を望むカットへ切る（切ると、寄りの"
        "カットのまま）")
    FIELD(float, finalAwakenHeroBack, 11.5f, "…そのカメラ：プレイヤーの後ろへ下がる距離 (m)",
          HIKARI::Range(0.5f, 30.0f))
    FIELD(float, finalAwakenHeroSide, 2.9f, "…横へずらす距離 (m。正はプレイヤーの右)", HIKARI::Range(-20.0f, 20.0f))
    FIELD(float, finalAwakenHeroHeight, -0.3f, "…ひょうたんからの高さ (m。負で見上げる)", HIKARI::Range(-5.0f, 10.0f))
    FIELD(float, finalAwakenHeroAim, 0.55f,
          "…見る向きを、ひょうたんから大蛇の頭へ寄せる割合（0 でひょうたん、1 で大蛇の頭が真ん中）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, finalAwakenHeroPull, 1.6f, "…カットの間に、さらに下がる距離 (m。押しのける波に押されるように)",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, finalAwakenHeroFov, 29.0f, "…縦の画角 (度)", HIKARI::Range(10.0f, 100.0f))
    FIELD(std::string, finalAwakenClip, "",
          "…プレイヤーのクリップ（空なら、攻撃のクリップ：ひょうたんを構えて大蛇を狙う姿。体の向きは、ふだんと同じ）")
    FIELD(float, finalAwakenClipFrom, 0.45f, "…クリップの始めの所（0〜1。構え始め）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, finalAwakenClipTo, 0.73f, "…クリップの終わりの所（0〜1。撃つ手前）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, finalAwakenTargetHeight, 0.3f, "…カメラが狙う所：手に持ったひょうたんからの高さ (m。ひょうたんと顔の間)",
          HIKARI::Range(-2.0f, 4.0f))
    FIELD(float, finalAwakenCameraFront, 1.7f, "…カメラ：狙う所から、プレイヤーの前へ離す距離 (m)", HIKARI::Range(0.3f, 20.0f))
    FIELD(float, finalAwakenCameraSide, 0.9f, "…横へずらす距離 (m。正はプレイヤーの右)", HIKARI::Range(-10.0f, 10.0f))
    FIELD(float, finalAwakenCameraHeight, -0.05f, "…狙う所からの高さ (m。負で見上げる)", HIKARI::Range(-5.0f, 10.0f))
    FIELD(float, finalAwakenCameraPush, 0.35f, "…カットの間に寄る距離 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, finalAwakenCameraFov, 38.0f, "…縦の画角 (度)", HIKARI::Range(10.0f, 100.0f))
    // 渡し：大蛇がいない時にゲームのカメラが向いておく所（プレイヤーの前のこの距離 m）
    static constexpr float finalCameraFocusDistance = 30.0f;
    FIELD(bool, finalRefillSmoke, true, "第 3 段階へ入る時に、ひょうたんの霧を満たす（追跡戦を満杯から始める）")
    static constexpr float finalWinDelaySeconds = 1.2f; // 追跡戦：大蛇の頭に追い付いてから、撃破にするまでの秒
    FIELD(bool, finalSkippable, true, "飛ばせる（跳ぶ入力の長押し。入力と長さは場面の「演出を飛ばす」）")
    FIELD(bool, finalGloomEnabled, true,
          "島の上の戦いの間、場を暗くし、低い所に黒い煙を立ち込めさせる（色調整の置き換えと、場の霞の箱）",
          HIKARI::Group("島の上の戦いの暗さ"),
          HIKARI::Tip("入りの演出から戦いへ渡る所で暗くなり始め、大蛇が逃げて続きの演出に入ると戻ります。場面の環境の"
                      "資産は変えません（色調整は置き換え、霞は実行中だけの箱）。"))
    FIELD(bool, finalGloomFog, false,
          "…地を這う黒い煙と、島を包む霞の箱も出す（切ると、色調整で暗くするだけ）")
    FIELD(float, finalGloomSeconds, 3.0f, "…暗くなる・戻る時間（秒）", HIKARI::Range(0.05f, 20.0f))
    FIELD(HIKARI::Vec3, finalGloomShadowsTint, (HIKARI::Vec3{0.55f, 0.56f, 0.63f}),
          "…暗い所の色の倍率（場面の環境の色調整に掛ける。1 で元のまま。光の量に掛かるので、0.3 で見た目は 6 割、"
          "0.55 で 8 割弱の明るさ。下げすぎると、プレイヤーと地面の火が見分けにくい）")
    FIELD(HIKARI::Vec3, finalGloomMidtonesTint, (HIKARI::Vec3{0.58f, 0.58f, 0.68f}),
          "…中間の色の倍率（青を赤と緑より残すと、草の黄色が褪せて煤けた色になる）")
    FIELD(HIKARI::Vec3, finalGloomHighlightsTint, (HIKARI::Vec3{0.7f, 0.68f, 0.76f}),
          "…明るい所の色の倍率（空と日の当たる草。下げすぎると大蛇の黒い煙が空に沈む）")
    FIELD(HIKARI::Vec3, finalHazeCenter, (HIKARI::Vec3{6.0f, 3401.0f, 11.0f}),
          "…地を這う黒い煙の箱の中心（世界。島の真ん中の地面の高さ）")
    FIELD(HIKARI::Vec3, finalHazeSize, (HIKARI::Vec3{420.0f, 16.0f, 420.0f}),
          "…地を這う黒い煙の箱の大きさ (m。高さが煙の層の厚み。縁は edge の割合でぼかす)")
    FIELD(HIKARI::Vec3, finalHazeColor, (HIKARI::Vec3{0.12f, 0.11f, 0.1f}),
          "…地を這う黒い煙の色（光を散らす色。0 に近いほど黒いが、黒すぎると煙の形が見えず暗くなるだけ）")
    FIELD(float, finalHazeDensity, 0.1f,
          "…地を這う黒い煙の濃さ（1 m あたりの減光。0.1 で 7 m 先が半分ほど隠れる。0.15 を超えると大蛇の体が煙に沈む）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, finalHazeScattering, 1.5f, "…光の散らし（1 で白っぽく光る。小さいほど煤のように黒い）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, finalHazeEdge, 0.45f, "…箱の縁をぼかす割合（各辺の半分の長さに対して）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, finalHazeNoise, 0.9f, "…煙のむら（0 で一様。大きいほど切れ切れの煙のかたまり）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, finalHazeNoiseScale, 0.06f, "…むらの細かさ（1 m あたりの周期。小さいほど大きなかたまり）",
          HIKARI::Range(0.001f, 2.0f))
    FIELD(HIKARI::Vec3, finalHazeWind, (HIKARI::Vec3{2.0f, 0.4f, 1.0f}), "…むらが流れる速さ (m/秒。煙が漂って見える)")
    FIELD(HIKARI::Vec3, finalPallSize, (HIKARI::Vec3{1000.0f, 180.0f, 1000.0f}),
          "…島を包む薄い黒い霞の箱の大きさ (m。中心は地を這う煙の箱の中心から、高さの半分だけ上)")
    FIELD(float, finalPallDensity, 0.004f, "…島を包む霞の濃さ（大きいと大蛇も霞む。霞が効くのは画面の体積の霧が届く距離まで：画質 High で 256 m）",
          HIKARI::Range(0.0f, 0.2f))
    FIELD(HIKARI::Vec3, finalPallColor, (HIKARI::Vec3{0.025f, 0.025f, 0.03f}), "…島を包む霞の色")
    FIELD(bool, arenaCameraEnabled, true, "島の上の戦い：大蛇の頭をロックした時の見せ方を、水平の距離で 3 段に変える",
          HIKARI::Group("島の上の戦いのカメラ", false),
          HIKARI::Tip("近（arenaCameraNearMeters 未満）は二人を引いて低く上向きに、中は見上げる構図、遠（arenaCameraFarMeters "
                      "より外）は柔らかいロック（画面の遊びを広くし、頭が画面の中にある間は回らない）。頭が真上を通る間は"
                      "向きを止め、過ぎてからゆっくり追います。頭が島の縁の下に隠れたら追いません。"))
    FIELD(float, arenaCameraNearMeters, 25.0f, "近と中の境（プレイヤーから頭までの水平の距離。m）", HIKARI::Range(1.0f, 200.0f))
    FIELD(float, arenaCameraFarMeters, 70.0f, "中と遠の境 (m)", HIKARI::Range(1.0f, 400.0f))
    FIELD(float, arenaCameraBlendMeters, 8.0f, "境の前後で、見せ方を混ぜる幅 (m)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, arenaCameraNearDistance, 9.5f, "近：軸から視点までの距離 (m)", HIKARI::Range(0.5f, 40.0f))
    FIELD(float, arenaCameraNearRise, 1.4f, "近：軸を上げる高さ (m)", HIKARI::Range(-3.0f, 8.0f))
    FIELD(float, arenaCameraNearLookUp, 8.0f, "近：見る向きだけの見上げ (度)", HIKARI::Range(-30.0f, 30.0f))
    FIELD(float, arenaCameraNearPitch, -2.0f, "近：見下ろしの基準 (度。負は見上げ)", HIKARI::Range(-60.0f, 60.0f))
    FIELD(float, arenaCameraNearMinPitch, -32.0f, "近：見上げの限度 (度。負。頭が高い時の上向きの上限)", HIKARI::Range(-85.0f, 30.0f))
    FIELD(float, arenaCameraNearPitchFollow, 0.55f, "近：頭が高い時に見上げる割合", HIKARI::Range(0.0f, 1.5f))
    FIELD(float, arenaCameraNearFov, 66.0f, "近：縦の画角 (度。0 は変えない)", HIKARI::Range(0.0f, 110.0f))
    FIELD(float, arenaCameraNearDeadZone, 0.08f, "近：画面の遊び（画面の幅の割合。頭がこの中なら回らない）", HIKARI::Range(0.0f, 0.5f))
    FIELD(float, arenaCameraNearSoftZone, 0.2f, "近：これより大きくずれたら遊びなしで追う（画面の幅の割合）", HIKARI::Range(0.0f, 0.5f))
    FIELD(float, arenaCameraNearMaxAngle, 10.0f, "近：遊びで構図の向きからずれてよい最大の角 (度)", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, arenaCameraMidDistance, 8.0f, "中：軸から視点までの距離 (m)", HIKARI::Range(0.5f, 40.0f))
    FIELD(float, arenaCameraMidRise, 1.1f, "中：軸を上げる高さ (m)", HIKARI::Range(-3.0f, 8.0f))
    FIELD(float, arenaCameraMidLookUp, 6.0f, "中：見る向きだけの見上げ (度)", HIKARI::Range(-30.0f, 30.0f))
    FIELD(float, arenaCameraMidPitch, 6.0f, "中：見下ろしの基準 (度。負は見上げ)", HIKARI::Range(-60.0f, 60.0f))
    FIELD(float, arenaCameraMidMinPitch, -20.0f, "中：見上げの限度 (度。負。頭が高い時の上向きの上限)", HIKARI::Range(-85.0f, 30.0f))
    FIELD(float, arenaCameraMidPitchFollow, 0.7f, "中：頭が高い時に見上げる割合", HIKARI::Range(0.0f, 1.5f))
    FIELD(float, arenaCameraMidFov, 62.0f, "中：縦の画角 (度。0 は変えない)", HIKARI::Range(0.0f, 110.0f))
    FIELD(float, arenaCameraMidDeadZone, 0.12f, "中：画面の遊び（画面の幅の割合。頭がこの中なら回らない）", HIKARI::Range(0.0f, 0.5f))
    FIELD(float, arenaCameraMidSoftZone, 0.26f, "中：これより大きくずれたら遊びなしで追う（画面の幅の割合）", HIKARI::Range(0.0f, 0.5f))
    FIELD(float, arenaCameraMidMaxAngle, 14.0f, "中：遊びで構図の向きからずれてよい最大の角 (度)", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, arenaCameraFarDistance, 7.0f, "遠：軸から視点までの距離 (m)", HIKARI::Range(0.5f, 40.0f))
    FIELD(float, arenaCameraFarRise, 0.8f, "遠：軸を上げる高さ (m)", HIKARI::Range(-3.0f, 8.0f))
    FIELD(float, arenaCameraFarLookUp, 4.0f, "遠：見る向きだけの見上げ (度)", HIKARI::Range(-30.0f, 30.0f))
    FIELD(float, arenaCameraFarPitch, 12.0f, "遠：見下ろしの基準 (度。負は見上げ)", HIKARI::Range(-60.0f, 60.0f))
    FIELD(float, arenaCameraFarMinPitch, -12.0f, "遠：見上げの限度 (度。負。頭が高い時の上向きの上限)", HIKARI::Range(-85.0f, 30.0f))
    FIELD(float, arenaCameraFarPitchFollow, 0.5f, "遠：頭が高い時に見上げる割合", HIKARI::Range(0.0f, 1.5f))
    FIELD(float, arenaCameraFarFov, 0.0f, "遠：縦の画角 (度。0 は変えない)", HIKARI::Range(0.0f, 110.0f))
    FIELD(float, arenaCameraFarDeadZone, 0.3f, "遠：画面の遊び（画面の幅の割合。頭がこの中なら回らない）", HIKARI::Range(0.0f, 0.5f))
    FIELD(float, arenaCameraFarSoftZone, 0.42f, "遠：これより大きくずれたら遊びなしで追う（画面の幅の割合）", HIKARI::Range(0.0f, 0.5f))
    FIELD(float, arenaCameraFarMaxAngle, 24.0f, "遠：遊びで構図の向きからずれてよい最大の角 (度)", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, arenaCameraYawSeconds, 0.3f, "頭の向きへ回るならし (秒)", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, arenaCameraYawMaxSpeed, 140.0f, "回る速さの上限 (度/秒)", HIKARI::Range(10.0f, 1000.0f))
    FIELD(float, arenaCameraAimHeight, 1.5f, "見る点：頭の中心からの高さ (m)", HIKARI::Range(-10.0f, 20.0f))
    FIELD(float, arenaCameraOverheadDegrees, 55.0f, "頭の仰角（プレイヤーから見上げる角）がこれを超えたら、向きを止める (度)",
          HIKARI::Range(20.0f, 89.0f))
    FIELD(float, arenaCameraRecoverSeconds, 0.6f, "…過ぎてから追い直すならし (秒)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, arenaCameraRecoverMaxSpeed, 90.0f, "…追い直す速さの上限 (度/秒)", HIKARI::Range(10.0f, 1000.0f))
    FIELD(float, arenaCameraHideBelow, 4.0f, "頭が島の地面よりこれだけ下にあり、縁の外にいる間は追わない (m)", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, arenaCameraEdgeMeters, 78.0f, "…島の縁（大蛇の外周の中心からの水平の距離。m）", HIKARI::Range(1.0f, 400.0f))
    FIELD(float, arenaCameraGround, 3402.0f, "…島の地面の高さ（世界の Y）", HIKARI::Range(-10000.0f, 10000.0f))
    FIELD(float, arenaCameraBitePullBack, 1.5f, "噛みつきの予備（首を縮める間）に引く距離 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, arenaCameraStuckPullBack, 3.5f,
          "噛みつきの頭が刺さってもがく間・引き抜く間に引く距離 (m。すぐそばの大きな頭が画面を覆わないように)",
          HIKARI::Range(0.0f, 12.0f))
    FIELD(bool, arenaCameraGlance, true, "ロックしていない時、画面の外で大蛇が技をためたら、カメラを少しそちらへ振り向ける")
    FIELD(float, arenaCameraGlanceDegrees, 25.0f, "…振り向ける角の上限 (度)", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, arenaCameraGlanceSeconds, 0.5f, "…振り向くならし (秒)", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, arenaCameraGlanceHold, 0.7f, "…振り向けを続ける秒", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, arenaCameraGlanceOffscreen, 35.0f, "…カメラの向きと頭の向きの差がこの角を超えたら、画面の外とみなす (度)",
          HIKARI::Range(0.0f, 180.0f))
    FIELD(
        bool, coilShowEnabled, true,
        "島の上の戦い：大蛇が島に巻き付く間（天へ伸びる → 螺旋で降りる → 叩きつける → 吠える）を、4 つのカットで見せる"
        "（プレイヤーは止まり、当たらない）",
        HIKARI::Group("島の上の戦いの巻き付きの見せ方", false),
        HIKARI::Tip(
            "1 カット目はプレイヤーの右肩の後ろから天へ伸びる頭を見上げ、2 カット目は頭の前を飛びながら、空から"
            "降りて迫る顔を見る。3 カット目は叩きつける少し前に切り、輪の内の低い所から、地を滑って首をもたげる体を追う。"
            "4 カット目は、プレイヤーの後ろの離れた所から長いレンズで、小さなプレイヤーの向こうに、大きく迫って吠える頭を"
            "見る。終わるとゲームのカメラへ混ぜて戻す。演出の間は、上下に黒帯を出す"))
    FIELD(int, coilShowStopFrames, 8, "巻き付きに入る命中：止める長さ (F。0 で止めない)", HIKARI::Range(0, 60))
    FIELD(float, coilShowMonoSeconds, 0.035f, "…白黒の閃きの長さ（実時間の秒。0 で出さない）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, coilShowShake, 0.6f, "…カメラの揺れの強さ（0〜1。0 で揺らさない）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, coilShowReturnSeconds, 0.7f, "叩きつけが終わってから、ゲームのカメラへ混ぜて戻す秒",
          HIKARI::Range(0.05f, 5.0f))
    FIELD(float, coilRiseBack, 4.2f, "1 カット目（天へ伸びる）：プレイヤーの後ろへ下がる距離 (m。頭への向きの逆)",
          HIKARI::Range(0.0f, 30.0f))
    FIELD(float, coilRiseSide, 1.7f, "…右へずらす距離 (m。負は左)", HIKARI::Range(-10.0f, 10.0f))
    FIELD(float, coilRiseHeight, 0.8f,
          "…プレイヤーの体の中心からの高さ (m。低すぎると、足もとの火と霧の中にカメラが入り、画面が火の色に染まる)",
          HIKARI::Range(-2.0f, 20.0f))
    FIELD(float, coilRisePush, 1.0f, "…カットの間に前へ寄る距離 (m)", HIKARI::Range(-10.0f, 10.0f))
    FIELD(float, coilRiseFov, 56.0f, "…縦の画角（始め。度）", HIKARI::Range(10.0f, 110.0f))
    FIELD(float, coilRiseFovEnd, 38.0f, "…縦の画角（終わり。度）", HIKARI::Range(10.0f, 110.0f))
    FIELD(float, coilRiseAimSeconds, 0.3f, "…見る点が頭を追う遅れ（秒。長いと頭が画面の上へ抜けていく）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, coilWrapEarlySeconds, 0.85f,
          "2 カット目（螺旋で降りる）：天へ伸び切るこの秒前に切る（上から、昇って来る顔を見下ろして始まる）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(
        float, coilWrapAhead, 28.0f, "…見えている頭から、進む向きの先へ離す距離 (m。始め)", HIKARI::Range(5.0f, 120.0f),
        HIKARI::Tip(
            "カメラは頭の前を、輪の内の側から顔を振り返りながら一緒に飛ぶ。終わりへ向けて頭が追い付き、画いっぱいに迫る。"))
    FIELD(float, coilWrapAheadEnd, 22.0f, "…その距離 (m。終わり。近いほど大きく迫る)", HIKARI::Range(3.0f, 120.0f))
    FIELD(float, coilWrapInside, 13.0f, "…輪の内の側へずらす距離 (m。0 で真正面、大きいほど横顔)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, coilWrapHeight, -2.0f, "…頭からの高さ (m。始め。負で見上げる)", HIKARI::Range(-30.0f, 30.0f))
    FIELD(float, coilWrapHeightEnd, -1.0f, "…頭からの高さ (m。終わり)", HIKARI::Range(-30.0f, 30.0f))
    FIELD(float, coilWrapLead, -1.5f, "…見る点を、頭から進む向きへ出す距離 (m。進む先に間を空ける)",
          HIKARI::Range(-20.0f, 20.0f))
    FIELD(float, coilWrapTurnSeconds, 0.35f, "…カメラの向きが、頭の進む向きの変わりに付いて行く遅れ (秒)",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, coilWrapFov, 44.0f, "…縦の画角（始め。度）", HIKARI::Range(5.0f, 110.0f))
    FIELD(float, coilWrapFovEnd, 40.0f, "…縦の画角（終わり。度）", HIKARI::Range(5.0f, 110.0f))
    FIELD(float, coilSlamLeadSeconds, 0.4f,
          "3 カット目（叩きつけ）：叩きつけるこの秒前に切る（頭が上から画へ飛び込んで来る所を見せる）",
          HIKARI::Range(0.0f, 1.5f))
    FIELD(float, coilSlamInside, 34.0f,
          "…叩きつける頭の所から、輪の内へカメラを置く距離 (m。近いと、吠える頭が画面からはみ出す)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, coilSlamSide, 8.0f, "…輪に沿ってずらす距離（m。正は頭が滑っていく側）", HIKARI::Range(-40.0f, 40.0f))
    FIELD(float, coilSlamHeight, 3.8f, "…高さ（m。カメラから頭までの手前の半分の、いちばん高い地面から）",
          HIKARI::Range(0.1f, 20.0f))
    FIELD(float, coilSlamPushBack, 0.6f, "…叩きつけの気流で後ろへ押される距離 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, coilSlamPushSeconds, 0.3f, "…押される秒", HIKARI::Range(0.02f, 3.0f))
    FIELD(float, coilSlamFov, 64.0f, "…縦の画角（始め。度）", HIKARI::Range(10.0f, 110.0f))
    FIELD(float, coilSlamFovEnd, 58.0f, "…縦の画角（終わり。度）", HIKARI::Range(10.0f, 110.0f))
    FIELD(float, coilRoarCutSeconds, 1.15f, "4 カット目（咆哮）：叩きつけてからこの秒で切る（首をもたげている途中）",
          HIKARI::Range(0.0f, 6.0f))
    FIELD(float, coilRoarBack, 25.0f,
          "…プレイヤーの後ろへ下がる距離（m。大蛇の逆の側。島の縁に近い時は、その手前まで）",
          HIKARI::Range(2.0f, 80.0f))
    FIELD(float, coilRoarSide, 3.2f, "…横へずらす距離 (m。正はカメラが右へ寄り、プレイヤーが画の左に立つ)",
          HIKARI::Range(-20.0f, 20.0f))
    FIELD(float, coilRoarEyeHeight, 2.0f, "…高さ（m。カメラからプレイヤーまでの地面のいちばん高い所から）",
          HIKARI::Range(0.2f, 30.0f))
    FIELD(float, coilRoarFov, 31.0f, "…縦の画角（始め。度。狭いほど、奥の大蛇が大きく迫って見える）",
          HIKARI::Range(5.0f, 110.0f))
    FIELD(float, coilRoarFovEnd, 27.0f, "…縦の画角（終わり。度）", HIKARI::Range(5.0f, 110.0f))
    FIELD(float, coilRoarHeadShare, 0.56f, "…見る所を、プレイヤーから大蛇の頭へ寄せる割合（0〜1）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, coilSlamBodyShare, 0.06f,
          "…見る点を、頭から叩きつけた所（地面の体）へ寄せる割合（0〜1。地面の体を画面の下に残す）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, coilSlamAimLift, 2.5f,
          "…見る点を、見えている頭の真ん中から上げる高さ (m。黒帯に頭の上が隠れないように)",
          HIKARI::Range(-10.0f, 20.0f))
    FIELD(float, coilSlamAimSeconds, 0.25f, "…見る点が頭を追う遅れ（秒。輪の内で吠える頭へ振り上げる）",
          HIKARI::Range(0.0f, 3.0f))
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
    FIELD(float, testFightInward, 0.0f,
          "確かめ用：島の上の戦いの始めに、プレイヤーを島の中心へこの長さだけ寄せる (m。0 は使わない。技を、縁から離れた"
          "所で撮る)",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(bool, testFaceSerpent, false,
          "確かめ用：演出の後も、ゲームのカメラを大蛇の頭へ向け続ける（前へ飛ぶだけで大蛇を追える）")
    FIELD(float, testAbsorbSeconds, 0.0f,
          "確かめ用：追跡戦に入ってからこの秒で、ひょうたんを空へ置いて大蛇を吸い込ませる（0 は使わない）",
          HIKARI::Range(0.0f, 120.0f))
    FIELD(float, testAbsorbScale, 25.0f, "確かめ用：…置くひょうたんの大きさ（倍率）", HIKARI::Range(1.0f, 60.0f))
    FIELD(HIKARI::Vec3, testAbsorbOffset, (HIKARI::Vec3{0.0f, 16.0f, 30.0f}),
          "確かめ用：…口を置く所（尾の先から：横・上・尾の後ろへ m）")

    FinalPhaseState state;
    FinalArenaCameraState arenaCamera;
    FinalCoilShowState coilShow;
};

} // namespace Project_TD2_2
