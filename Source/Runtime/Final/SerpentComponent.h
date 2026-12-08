#pragma once

#include <string>

#include "HIKARI/Game.h"
#include "HIKARI/Project/ValueTypes.h"
#include "SerpentRuntime.h"
#include "SerpentTypes.h"

namespace Project_TD2_2 {

// 第 3 段階の黒い煙の大蛇の部品：場面の Serpent 物体に付ける。規則（SerpentRules）が固定 tick ごとに state を書き、
// 見た目は描画のフレームで state を読むだけ。動きは、演出の拍（FinalPhase の Final.Erupt・Final.Roar・Final.Settle）が
// 段階を切り替える。
struct Serpent : HIKARI::Component {
    HIKARI_COMPONENT(Serpent, "黒い煙の大蛇（第 3 段階）")
    FIELD(float, bodyRadius, 3.2f, "体の太さ（頭のすぐ後ろの半径 m）", HIKARI::Range(0.2f, 20.0f),
          HIKARI::Group("大蛇の体"))
    FIELD(
        float, serpentLength, 100.0f, "体の長さの上限（追跡戦。m。超えた尾は消える）", HIKARI::Range(5.0f, 400.0f),
        HIKARI::Tip("体をすべて流体の煙で作る時、胴と尾の煙の源の数（SerpentLook.fluidChunkCount）で届く長さが決まり、"
                    "追跡戦の太さでは 70 m ほどです。それより長くしても、見える体は伸びません。"))
    FIELD(float, spineSpacing, 1.5f, "背骨の点の間の下限 (m。体が長い時は、長さ ÷ 点の数まで広げる)",
          HIKARI::Range(0.3f, 10.0f))
    FIELD(float, showLength, 150.0f, "演出（決まった道筋）の間の体の長さの上限 (m)", HIKARI::Range(5.0f, 400.0f))
    FIELD(float, showShrinkSeconds, 4.0f,
          "追跡戦に入って、体の長さを演出の長さから追跡戦の長さへ縮める秒（尾が追い付く）", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, upRelaxSeconds, 0.8f, "頭の上の向きを、世界の上へ戻すならし（秒。0 は戻さない）",
          HIKARI::Range(0.0f, 10.0f))

    FIELD(std::string, showPathFile, "Final/serpent_show_path.csv",
          "演出の道筋の表（Data/ からの場所。列 t,x,y,z。t は Final.Erupt からの秒、位置は舞台の空間）",
          HIKARI::Group("演出の道筋"))
    FIELD(float, fallbackCircleRadius, 30.0f, "表が読めない時：その場で回る輪の半径 (m)", HIKARI::Range(5.0f, 200.0f))
    FIELD(float, fallbackCircleSpeed, 20.0f, "…回る速さ (m/秒)", HIKARI::Range(1.0f, 100.0f))

    FIELD(float, chaseCenterX, 0.0f, "追跡戦の輪の中心 X（世界。島の真ん中）", HIKARI::Range(-5000.0f, 5000.0f),
          HIKARI::Group("追跡戦の道筋"))
    FIELD(float, chaseCenterZ, 0.0f, "追跡戦の輪の中心 Z（世界）", HIKARI::Range(-5000.0f, 5000.0f))
    FIELD(float, chaseRadiusMin, 170.0f, "輪の水平の半径の下限 (m)", HIKARI::Range(20.0f, 2000.0f))
    FIELD(float, chaseRadiusMax, 320.0f, "輪の水平の半径の上限 (m)", HIKARI::Range(20.0f, 2000.0f))
    FIELD(float, chaseHeightMin, 3450.0f, "輪の高さの下限（世界の Y。雲海の雲の頂より上にすると、体が雲に埋もれない）",
          HIKARI::Range(-10000.0f, 10000.0f))
    FIELD(float, chaseHeightMax, 3505.0f, "輪の高さの上限（世界の Y）", HIKARI::Range(-10000.0f, 10000.0f))
    FIELD(float, chaseWeaveMeters, 11.0f,
          "大蛇の蛇行の振れ幅 (m。輪から左右へ。プレイヤーの道は輪の真上をまっすぐ進むので、体がくねって見える)",
          HIKARI::Range(0.0f, 80.0f))
    FIELD(float, chaseWeaveWavelength, 120.0f, "大蛇の蛇行の 1 周期の長さ (m)", HIKARI::Range(20.0f, 2000.0f))
    FIELD(int, chaseLoopSeed, 7, "輪の起伏の形の種（同じ種なら同じ輪）", HIKARI::Range(0, 100000))
    FIELD(float, chaseLookAheadMeters, 18.0f,
          "頭が狙う、道の先の点までの長さ (m。長いほど蛇行を内側へ切って、振れ幅が小さくなる)",
          HIKARI::Range(5.0f, 400.0f))
    FIELD(float, chaseTurnDegreesPerSecond, 75.0f, "頭が向きを変えられる速さ（度/秒）", HIKARI::Range(5.0f, 360.0f))

    FIELD(float, chaseFleeSpeedStart, 32.0f,
          "逃げる速さの上限：追い始め (m/秒。筋斗雲のブースト 32 と同じくらいにすると、始めは付いて行くのがやっとで、"
          "疲れるにつれて差が詰まる。下げるほど、早く追い付ける)",
          HIKARI::Range(1.0f, 200.0f), HIKARI::Group("追跡戦の速さ"))
    FIELD(float, chaseFleeSpeedEnd, 10.0f,
          "逃げる速さの上限：疲れ切った時 (m/秒。筋斗雲の巡航 16 より遅くすると、ブーストしなくても追い付ける)",
          HIKARI::Range(1.0f, 200.0f))
    FIELD(float, chaseTireSeconds, 26.0f,
          "追う段に入ってから、上限が追い始めから疲れ切った時まで下がる秒（付いて来ていなくても下がる。追い付くまでの"
          "長さは、ほぼこれで決まる）",
          HIKARI::Range(1.0f, 600.0f))
    FIELD(float, chaseSpeedGain, 0.6f,
          "保つ距離とのずれを速さへ足す強さ（1/秒。速さ＝プレイヤーが頭へ近づく速さ＋強さ×（保つ距離 − 今の距離）。"
          "上限までしか出せないので、上限が下がると近づける）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, chaseMinSpeed, 8.0f, "大蛇の速さの下限 (m/秒。プレイヤーが止まっている・遠い間は、これで待つ)",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(float, chaseSpeedChangePerSecond, 25.0f, "大蛇が速さを変えられる強さ (m/秒²。演出の速さから下げる時も)",
          HIKARI::Range(1.0f, 500.0f))
    FIELD(float, chaseStartGap, 100.0f,
          "保つ距離：追い始め (m。プレイヤーから頭まで。体の長さと同じくらいだと、尾の所から追う)",
          HIKARI::Range(10.0f, 400.0f))
    FIELD(float, chaseNearGap, 8.0f,
          "保つ距離：疲れ切った時 (m。疲れるほど、こちらへ寄る。追い付いたと数える距離より短くすると、疲れ切る頃には"
          "大蛇の方から追い付かせる)",
          HIKARI::Range(5.0f, 400.0f))
    FIELD(float, chaseFollowSlack, 60.0f,
          "保つ距離よりこれ以上離れている間は、付いて来ていない扱い (m。攻撃をしない。疲れは進む)",
          HIKARI::Range(1.0f, 200.0f))
    FIELD(float, chaseCatchDistance, 20.0f, "頭までの距離がこれ以下になったら、追い付いた（勝ち。m）",
          HIKARI::Range(1.0f, 80.0f))
    FIELD(float, chaseCaughtFadeSeconds, 2.5f, "追い付いた後、大蛇が消えていく秒", HIKARI::Range(0.1f, 20.0f))
    FIELD(float, chaseOpeningMaxSeconds, 3.0f,
          "始めの段（攻撃しないで待つ）の秒の上限。プレイヤーが付いて来なくても、これで追う段へ進む",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, chaseForceSeconds, 34.0f,
          "追う段がこの秒続いても追い付かれていなければ、逃げるのをやめて大蛇の方からプレイヤーへ来る（止まっている"
          "プレイヤーでも終わる）",
          HIKARI::Range(5.0f, 300.0f))
    FIELD(float, chaseForceSpeed, 30.0f, "…来る時の速さ (m/秒)", HIKARI::Range(5.0f, 55.0f),
          HIKARI::Tip("見た目（SerpentLook）の fluidBodyMaxSpeed に近づくと、体を流体の煙で作れなくなります。"
                      "それより遅くします。"))
    FIELD(float, chaseForceAbove, 6.0f, "…来る時に狙う所の、プレイヤーからの高さ (m。頭の上をかすめて来る)",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, chaseReverseAhead, 220.0f,
          "プレイヤーが進む先のこの道のりより近くに回り込んだら、向きを変えて逆へ逃げる (m)",
          HIKARI::Range(10.0f, 800.0f))
    FIELD(float, chaseReverseCooldown, 6.0f, "…向きを変えた後、次に変えられるまでの秒", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, chaseReverseUntilProgress, 0.5f,
          "…疲れの進み（0〜1）がこれを超えたら、もう向きを変えない（逃げ回らずに追い付かせる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, chaseEvadeRange, 140.0f,
          "プレイヤーがこの距離より近いと、反対側へよける (m。近いほど大きく。疲れるほど小さく、疲れ切るとよけない)",
          HIKARI::Range(5.0f, 600.0f))
    FIELD(float, chaseEvadeSide, 15.0f, "…左右へよける量の上限 (m。道筋から外す)", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, chaseEvadeUp, 8.0f, "…上下へよける量の上限 (m)", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, chaseEvadeSeconds, 1.2f, "…よける量のならし（秒）", HIKARI::Range(0.05f, 10.0f))
    FIELD(float, chaseWaitDistance, 150.0f, "プレイヤーがこれより離れたら、下限の速さへ落として待つ (m)",
          HIKARI::Range(10.0f, 2000.0f))
    FIELD(float, chaseReturnDistance, 220.0f,
          "これより離れたら、輪を外れてプレイヤーの前の輪の点へ戻る (m。待つ距離まで近づくか、その点に着いたら輪へ"
          "戻る。演出の終わりに遠くにいる時も、まずこれで戻って来る)",
          HIKARI::Range(10.0f, 5000.0f))
    FIELD(float, chaseReturnSpeed, 48.0f,
          "…戻る間の速さの上限 (m/秒。着くまでに下限の速さへ落とし切れるよう、近づくと自分で落とす)",
          HIKARI::Range(1.0f, 300.0f),
          HIKARI::Tip("見た目（SerpentLook）の fluidBodyMaxSpeed に近づくと、体を流体の煙で作れなくなります。"
                      "それより遅くします。"))

    FIELD(float, wallHalfWidth, 110.0f,
          "空気の壁：大蛇の道筋（島の周りの輪）から左右へ動ける幅の半分 (m。輪の内側を近道して追えるよう、広く取る)",
          HIKARI::Range(5.0f, 400.0f), HIKARI::Group("空気の壁"))
    FIELD(float, wallUp, 70.0f, "空気の壁：道筋から上へ動ける高さ (m)", HIKARI::Range(2.0f, 400.0f))
    FIELD(float, wallDown, 40.0f, "空気の壁：道筋から下へ動ける高さ (m。下げすぎると雲海に潜る)",
          HIKARI::Range(2.0f, 400.0f))
    FIELD(float, wallSoftMeters, 10.0f, "空気の壁：壁の手前で、外向きの速さを弱め始める距離 (m)",
          HIKARI::Range(0.5f, 100.0f))
    FIELD(float, wallReturnSpeed, 20.0f, "空気の壁：壁の外にいる時に、中へ戻す速さの上限 (m/秒)",
          HIKARI::Range(1.0f, 100.0f))

    FIELD(float, chaseFirstAttackSeconds, 2.0f, "追う段に入ってから最初の攻撃までの秒", HIKARI::Range(0.0f, 60.0f),
          HIKARI::Group("攻撃の間合い"))
    FIELD(float, attackIntervalFar, 4.0f, "攻撃の間の秒：追い始め（頭が遠い）", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, attackIntervalNear, 3.0f, "攻撃の間の秒：頭のすぐ後ろ（近づくほど、こちらへ寄る）",
          HIKARI::Range(0.5f, 60.0f))
    FIELD(float, attackIntervalJitter, 0.25f, "…その秒を前後へ揺らす割合", HIKARI::Range(0.0f, 0.9f))
    FIELD(int, attackSeed, 20261205, "攻撃の選び方の種（同じ種なら同じ並び）", HIKARI::Range(0, 2147483647))
    FIELD(float, attackMidProgress, 0.33f, "追い上げの割合がこれを超えたら、中盤の攻撃（続けて来る幕・追う雷）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, attackNearProgress, 0.66f, "…これを超えたら、終盤の攻撃（縦と横の雷が同時）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, attackMistChance, 0.4f, "霧の塊を選ぶ割合（残りは雷。続けては選ばない）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, attackMistGuaranteeFraction, 0.25f, "霧の量がこの割合（容量に対して）より少ないと、次は必ず霧",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(bool, chaseHitsCanKill, false,
          "追跡戦の雷・霧で倒れる（切ってあると、雲に乗っている間は HP が 1 残る。仕上げの見せ場なので、入れない限り"
          "倒れない）")

    FIELD(int, boltLanes, 7, "縦の雷の列の数（真ん中の列が、出した時のプレイヤーの所）", HIKARI::Range(3, 9),
          HIKARI::Group("雷"))
    FIELD(float, boltLaneSpacing, 6.0f, "縦の雷の列の間 (m)", HIKARI::Range(1.0f, 30.0f))
    FIELD(int, boltLevels, 3, "横の雷の段の数（真ん中の段が、出した時のプレイヤーの高さ）", HIKARI::Range(3, 5))
    FIELD(float, boltLevelSpacing, 4.5f, "横の雷の段の間 (m)", HIKARI::Range(1.0f, 30.0f))
    FIELD(float, boltHalfWidth, 2.3f, "縦の雷が当たる幅の半分（雷の線から左右へ。m）", HIKARI::Range(0.2f, 20.0f))
    FIELD(float, boltHalfHeight, 1.6f, "横の雷が当たる高さの半分（雷の線から上下へ。m）", HIKARI::Range(0.2f, 20.0f))
    FIELD(float, boltChargeSeconds, 1.4f, "予兆の秒：追い始め（この後に落ちる。その間に列・段から外れる）",
          HIKARI::Range(0.1f, 5.0f))
    FIELD(float, boltChargeNearSeconds, 1.05f, "予兆の秒：頭のすぐ後ろ（近づくほど、こちらへ寄る）",
          HIKARI::Range(0.1f, 5.0f))
    FIELD(float, boltLockSeconds, 0.2f, "落ちるこの秒前から、雷の位置を動かさない", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, boltStrikeSeconds, 0.1f, "落ちた光の秒（当たりは落ちた tick に 1 度だけ）", HIKARI::Range(0.02f, 1.0f))
    FIELD(float, boltFadeSeconds, 0.5f, "残る光の秒", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, boltSweepGapSeconds, 0.55f, "続けて来る幕・追う雷の、1 つずつの間の秒", HIKARI::Range(0.1f, 3.0f))
    FIELD(float, boltAboveMeters, 60.0f, "縦の雷を、プレイヤーの高さから上へ伸ばす長さ (m)",
          HIKARI::Range(5.0f, 300.0f))
    FIELD(float, boltBelowMeters, 50.0f, "縦の雷を、プレイヤーの高さから下へ伸ばす長さ (m)",
          HIKARI::Range(5.0f, 300.0f))
    FIELD(float, boltSideMeters, 55.0f, "横の雷を、プレイヤーの所から左右へ伸ばす長さ (m)", HIKARI::Range(5.0f, 300.0f))
    FIELD(float, boltDamage, 8.0f, "威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, boltRecoverSpeed, 0.0f,
          "当てた時に、大蛇の逃げる速さの上限が戻る分 (m/秒。その分、追い付くのが遅れる。0 は戻さない)",
          HIKARI::Range(0.0f, 30.0f))
    FIELD(float, boltChargeFallSeconds, 0.3f, "落ちた後、溜めの光（charge）が 0 へ戻る秒", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, boltHitSlowSeconds, 0.25f, "当たった後、雲が遅くなる秒（雲からは落ちない）", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, boltHitSpeedScale, 0.85f, "…その間の、雲の速さの倍率", HIKARI::Range(0.05f, 1.0f))

    FIELD(int, mistCountMin, 2, "霧：一度に吐く数の下限", HIKARI::Range(1, 4), HIKARI::Group("霧の塊"))
    FIELD(int, mistCountMax, 3, "霧：一度に吐く数の上限", HIKARI::Range(1, 4))
    FIELD(float, mistRadius, 2.2f, "霧：塊の半径 (m)", HIKARI::Range(0.3f, 10.0f))
    FIELD(float, mistMeetSeconds, 3.0f, "霧：吐かれてから、プレイヤーとすれ違うまでの秒", HIKARI::Range(0.5f, 10.0f))
    FIELD(float, mistMeetStepSeconds, 0.45f, "霧：2 つ目からの塊は、この秒ずつ後ですれ違う", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, mistSpawnAheadMax, 120.0f,
          "霧：吐く所の、プレイヤーの前への長さの上限 (m。頭がこれより遠い時は体から吐く)",
          HIKARI::Range(10.0f, 400.0f))
    FIELD(float, mistSettleShare, 0.7f, "霧：すれ違うまでの道のりのこの割合で、すれ違う列・段に着く",
          HIKARI::Range(0.1f, 1.0f))
    FIELD(float, mistPassMeters, 14.0f, "霧：吸われずに、プレイヤーの後ろへこれだけ過ぎたら薄れて消える (m)",
          HIKARI::Range(1.0f, 100.0f))
    FIELD(float, mistPullSeconds, 0.35f, "霧：吸い込みに捕まってから入りきるまでの秒", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, mistSmoke, 20.0f, "霧：吸った時に増える霧の量", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, mistTireSpeed, 3.0f, "霧：吸った時に、大蛇の逃げる速さの上限が下がる分 (m/秒。吸うほど早く追い付ける)",
          HIKARI::Range(0.0f, 30.0f))
    FIELD(float, mistDamage, 4.0f, "霧：吸わずに当たった時の威力（雲からは落ちない）", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, mistCatchRange, 12.0f, "霧：ひょうたんの口から捕まえられる距離 (m)", HIKARI::Range(1.0f, 40.0f))
    FIELD(float, mistCatchFanDegrees, 80.0f,
          "霧：捕まえられる扇の片側の角度（度。ひょうたんの向きから左右へ。高さの差は問わない）",
          HIKARI::Range(5.0f, 90.0f))
    FIELD(float, mistCatchOverheadMeters, 2.5f,
          "霧：真上・真下の扱いにする水平の距離 (m)。この内側の塊は、向きに関係なく捕まえられる",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, mistPlayerRadius, 1.0f, "霧：プレイヤーに当たる半径（塊の半径に足す。m）", HIKARI::Range(0.1f, 5.0f))
    FIELD(float, mistBurstSeconds, 0.35f, "霧：弾けた塊を残す秒", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, mistFadeSeconds, 0.6f, "霧：薄れて消える秒", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, mistHitSlowSeconds, 0.15f, "霧：当たった後、雲が遅くなる秒", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, mistHitSpeedScale, 0.8f, "…その間の、雲の速さの倍率", HIKARI::Range(0.05f, 1.0f))

    FIELD(float, absorbCatchSeconds, 2.2f, "吸い込み：尾の先が渦に巻かれて口に届くまでの秒（捕まる）",
          HIKARI::Group("吸い込み"), HIKARI::Range(0.2f, 20.0f))
    FIELD(float, absorbSeconds, 5.4f, "吸い込み：尾の先が口に届いてから、頭が入りきるまでの秒（引き込む）",
          HIKARI::Range(1.0f, 40.0f))
    FIELD(int, absorbYanks, 4, "吸い込み：引き込む回数（1 回ごとに、こらえてから一気に引かれる）", HIKARI::Range(1, 12))
    FIELD(float, absorbYankHold, 0.38f, "…1 回のうち、こらえている間の割合（残りの間に一気に引かれる）",
          HIKARI::Range(0.0f, 0.9f))
    FIELD(float, absorbYankGrowth, 0.1f,
          "…後の回ほど長く引かれる度合い（0 で毎回同じ長さ。1 で、2 回目は 2 倍・3 回目は 3 倍）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, absorbStretchScale, 0.6f, "…一気に引かれている間の、引き伸ばされた体の太さ（倍率）",
          HIKARI::Range(0.1f, 1.0f))
    FIELD(float, absorbMaxSpeed, 50.0f,
          "吸い込み：体が口へ滑る速さの上限 (m/秒。60 を超えると、流体の煙が丸い玉の列になる)",
          HIKARI::Range(5.0f, 58.0f))
    FIELD(float, absorbFunnelLength, 30.0f, "吸い込み：口の前の渦の長さ（口から外へ。m）", HIKARI::Range(2.0f, 120.0f))
    FIELD(float, absorbFunnelRadius, 11.0f, "吸い込み：渦のいちばん外の半径 (m)", HIKARI::Range(1.0f, 60.0f))
    FIELD(float, absorbFunnelTurns, 1.1f, "吸い込み：渦を巻く回数", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, absorbThrashMeters, 5.5f, "吸い込み：もがいて体を振る幅（頭の側でいちばん大きい。m）",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, absorbThrashWavelength, 46.0f, "…振れの波の 1 つの長さ (m)", HIKARI::Range(5.0f, 200.0f))
    FIELD(float, absorbThrashSeconds, 1.5f, "…1 往復の秒", HIKARI::Range(0.2f, 10.0f))
    FIELD(float, absorbShrinkMeters, 26.0f,
          "吸い込み：頭が口までこの長さに近づいたら、頭と体を細くし始める (m。口へ絞り込まれて入る)",
          HIKARI::Range(1.0f, 120.0f))
    FIELD(float, absorbShrinkScale, 0.3f, "…口へ入る時の太さ（倍率）", HIKARI::Range(0.05f, 1.0f))

    FIELD(float, arenaCenterX, 6.0f, "島の上の戦い：頭が回る外周の中心 X（世界。島の真ん中）",
          HIKARI::Range(-5000.0f, 5000.0f), HIKARI::Group("島の上の戦い"))
    FIELD(float, arenaCenterZ, 11.0f, "…中心 Z（世界）", HIKARI::Range(-5000.0f, 5000.0f))
    FIELD(float, arenaRadius, 92.0f, "頭が回る外周の半径 (m。島の縁は中心から 80〜90 m ほど)",
          HIKARI::Range(10.0f, 600.0f))
    FIELD(float, arenaHeight, 3412.0f, "頭が回る高さ（世界の Y。島の地面は 3400〜3404 ほど）",
          HIKARI::Range(-10000.0f, 10000.0f))
    FIELD(float, arenaBobMeters, 4.0f, "…上下のうねりの幅 (m)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, arenaBobWavelength, 110.0f, "…上下のうねりの 1 周期の長さ (m。外周の上の道のり)",
          HIKARI::Range(10.0f, 2000.0f))
    FIELD(float, arenaWeaveMeters, 6.0f, "…内外へのうねりの幅 (m。体の長さの 0.03〜0.1 倍が蛇らしい)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, arenaWeaveWavelength, 70.0f, "…内外へのうねりの 1 周期の長さ (m。体の長さの 0.4〜0.7 倍)",
          HIKARI::Range(10.0f, 2000.0f))
    FIELD(float, arenaSpeed, 18.0f, "外周を回る速さ (m/秒)", HIKARI::Range(1.0f, 50.0f))
    FIELD(float, arenaAcceleration, 12.0f, "速さを変えられる強さ (m/秒²)", HIKARI::Range(0.5f, 200.0f))
    FIELD(float, arenaLength, 120.0f, "島の上の戦いの体の長さ (m)", HIKARI::Range(5.0f, 400.0f))
    FIELD(float, arenaLookAheadMeters, 16.0f, "頭が狙う、外周の上の先の点までの道のり (m)", HIKARI::Range(2.0f, 200.0f))
    FIELD(float, arenaTurnDegreesPerSecond, 70.0f, "頭が向きを変えられる速さ（度/秒）", HIKARI::Range(5.0f, 720.0f))
    FIELD(float, arenaReturnDistance, 30.0f,
          "外周からこれより離れている間は、戻る速さで外周へ向かう (m。入りの演出の終わりに空にいる時など)",
          HIKARI::Range(1.0f, 2000.0f))
    FIELD(float, arenaReturnSpeed, 40.0f, "…戻る速さ (m/秒)", HIKARI::Range(1.0f, 50.0f),
          HIKARI::Tip("見た目（SerpentLook）の fluidBodyMaxSpeed に近づくと、体を流体の煙で作れなくなります。"
                      "それより遅くします。"))
    FIELD(float, arenaHealth, 2400.0f, "HP（ひょうたんの弾 1 発は 120 ほど）", HIKARI::Range(1.0f, 100000.0f))
    FIELD(float, arenaHeadHitRadius, 4.5f, "頭の当たりの半径 (m。頭の中心から)", HIKARI::Range(0.1f, 30.0f))
    FIELD(float, arenaBodyHitScale, 1.0f, "胴の当たりの半径（体の太さに掛ける倍率。0 で胴に当たらない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, arenaBodyHitLength, 90.0f, "胴の当たりがある長さ（頭の後ろから m。尾の先は細いので外す）",
          HIKARI::Range(0.0f, 400.0f))
    FIELD(float, arenaBodyDamageShare, 0.25f, "胴に当たった時の威力の割合（頭は満額）", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, arenaHeadHitsToDown, 4,
          "頭にこの回数当てると崩れる（決まるのは、いまの動きが終わってから。崩れに入ると数え直す）",
          HIKARI::Range(1, 50))
    FIELD(float, arenaDownSeconds, 5.0f, "崩れ：崩れてから外周へ戻り始めるまでの秒（伏せに落ちる間を含む）",
          HIKARI::Range(0.5f, 30.0f))
    FIELD(float, arenaDownInward, 25.0f, "崩れ：伏せる所（頭がいた所から、島の中心へ m。島の縁は中心から 75〜92 m）",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(float, arenaDownLift, 2.5f, "崩れ：伏せた頭の中心の、地面からの高さ (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, arenaDownFallbackHeight, 3403.0f, "崩れ：地面が見つからない時の、地面の高さ（世界の Y）",
          HIKARI::Range(-10000.0f, 10000.0f))
    FIELD(float, arenaDownSpeed, 26.0f, "崩れ：伏せる所へ落ちる速さ (m/秒)", HIKARI::Range(1.0f, 50.0f))
    FIELD(float, arenaFleeSpeed, 45.0f, "HP が空：空へ逃げる速さ (m/秒)", HIKARI::Range(1.0f, 50.0f))
    FIELD(float, arenaFleeClimb, 2.0f, "…逃げる向きの、上向きの割合（外向き 1 に対して）", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, swayMaxSpeed, 50.0f, "島の上の戦い：頭の速さの上限 (m/秒。流体の煙が玉にならない速さ)",
          HIKARI::Range(5.0f, 60.0f), HIKARI::Group("島の上の戦いの体の動き"))
    FIELD(float, swaySideMeters, 7.0f, "体を伝う横の波の幅（尾の端。m。体の長さの 0.03〜0.1 倍）",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, swayUpMeters, 2.5f, "…縦の波の幅（尾の端。m）", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, swayWavelength, 65.0f, "…波 1 つの長さ (m。体の長さの 0.4〜0.7 倍)", HIKARI::Range(5.0f, 400.0f))
    FIELD(float, swaySlip, 0.8f, "…進む速さ ÷ 波が尾へ流れる速さ（1 より小さいほど、波が進むより速く後ろへ流れる）",
          HIKARI::Range(0.2f, 1.5f))
    FIELD(float, swayIdleSpeed, 8.0f, "…止まっている時も波が流れる速さ (m/秒)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, swayNeckMeters, 10.0f, "…頭の後ろの、波を入れない首の長さ (m。首が波を吸い取り、頭は揺れない)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, swayHeadShare, 0.3f, "…首のすぐ後ろの波の幅（尾の端に対する割合。尾ほど大きく揺れる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, swaySurgeShare, 0.25f, "波の一押しごとの速さの伸び（巡航の速さに対する割合。0 で一定の速さ）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, swayFaceSeconds, 0.5f, "頭の向きが見る点を追う秒（大きいほどゆったり）", HIKARI::Range(0.02f, 5.0f))
    FIELD(float, swayFaceMaxDegrees, 35.0f, "頭の向きが、進む向きから外れてよい角（度。首が曲がる量。大きいと頭の煙と胴の煙の継ぎ目が開く）",
          HIKARI::Range(0.0f, 120.0f))
    FIELD(float, swayWatchRange, 160.0f, "この距離より近いプレイヤーを見続ける (m。遠ければ進む向きを見る)",
          HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, swayBankScale, 1.0f, "曲がる時に内側へ傾く強さ（横の加速度から決まる傾きに掛ける倍率）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, swayBankMaxDegrees, 35.0f, "…傾きの上限（度）", HIKARI::Range(0.0f, 80.0f))
    FIELD(float, swayBankSeconds, 0.4f, "…傾きが追い付く秒", HIKARI::Range(0.02f, 5.0f))
    FIELD(float, swayRecoilDegrees, 35.0f, "頭に当たった時、頭がのけぞる角（度）", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, swayRecoilMeters, 5.0f, "…のけぞりの波の幅 (m。首から尾へ伝わる)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, swayRecoilSpeed, 50.0f, "…のけぞりの波が尾へ伝わる速さ (m/秒)", HIKARI::Range(5.0f, 400.0f))
    FIELD(float, swayRecoilSeconds, 1.2f, "…のけぞりが収まる秒（頭が戻り、波が弱まる）", HIKARI::Range(0.1f, 10.0f))
    FIELD(std::string, testAttack, {},
          "確かめ用：攻撃をこれだけにする（Curtain・Bars・Sweep・Cross・Aimed・Mist。空なら選ぶ）",
          HIKARI::Group("確かめ用"))
    FIELD(float, testFleeSpeed, 0.0f, "確かめ用：逃げる速さの上限を、追い始めからこの値にする (m/秒。0 は使わない)",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(int, traceEveryFrames, 0, "確かめ用：この F ごとに状態を記録へ書く（0 は書かない）", HIKARI::Range(0, 600))
    FIELD(float, testArenaHitSeconds, 0.0f, "確かめ用：島の上の戦いの間、この秒ごとに頭へ当てる（0 は使わない）",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, testArenaHitDamage, 150.0f, "確かめ用：…当てる威力", HIKARI::Range(0.0f, 100000.0f))
    NOTE(
        "演出の拍 Final.Erupt で崖の下から現れて決まった道筋をたどり、Final.Roar で吠え、Final.Fight から島の上の"
        "戦いになります（島の外周を回り、頭と胴に弾が当たる。頭に決めた回数当てると、いまの動きの後で崩れる）。HP が"
        "空になると空へ逃げ、雲を呼ぶ演出の Final.Settle から追跡戦に切り替わります。追跡戦：筋斗雲はふだんどおり自由に飛べます（離れすぎる所に空気の壁）。大蛇は島の周りを、"
        "距離を保って逃げます。前へ回り込むと向きを変えて逃げ、横から寄ると反対へよけます。大蛇は時間とともに疲れて"
        "遅くなり（ブーストすれば始めから差が詰まり、巡航だけでもやがて追い付けます）、黒い霧の塊を吸うとさらに"
        "遅くなります。疲れるほど、よけず、向きも変えなくなります。chaseForceSeconds たっても追い付かれていなければ、"
        "大蛇の方から来ます。頭に届けば勝ちです。追跡戦の雷・霧では、chaseHitsCanKill を入れない限り倒れません。"
        "舞台（崖の縁の印）はボスの FinalPhase が決めて渡します。")

    // 規則と見た目の間で受け渡す状態（規則だけが書く）。
    SerpentState state;
    // いまの段階に入ってからの秒（規則の時計）と、現れてからの秒（背骨の記録の時刻）。
    float modeSeconds = 0.0f;
    float clock = 0.0f;
    // 舞台：決まった道筋の原点（崖の縁の足元）と向き（+Z が場の内）。FinalPhase が演出の始めに渡す。
    HIKARI::GameProjectFloat3 stageOrigin{};
    float stageYaw = 0.0f;
    bool stageKnown = false;
    // 決まった道筋の時刻（Final.Erupt からの資産の秒）。自分の時計で進め、演出が流れている間は FinalPhase が毎 tick
    // 渡す資産の時刻（scriptTarget）へならして寄せる（残り tick が 0 の間は自分の時計だけ）。scriptRate は資産を流す速さ。
    float scriptSeconds = 0.0f;
    float scriptTarget = 0.0f;
    float scriptRate = 1.0f;
    int scriptClockTicks = 0;
    bool scriptClockKnown = false;
    // 体の長さの上限の今の値と、追跡戦の初めの値（縮める元）。
    float lengthCap = 0.0f;
    float shrinkFrom = 0.0f;
    SerpentShowPath path;
    SerpentTrail trail;
    SerpentChaseRuntime chase;
    SerpentAttackRuntime attack;
    SerpentAbsorbRuntime absorb;
    SerpentArenaRuntime arena;
    SerpentSwayRuntime sway;
    // 確かめ用の記録の数え。
    uint64_t tick = 0;
};

} // namespace Project_TD2_2
