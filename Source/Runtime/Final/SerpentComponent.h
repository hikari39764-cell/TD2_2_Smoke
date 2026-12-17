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
    static constexpr float bodyRadius = 3.2f; // 体の太さ（頭のすぐ後ろの半径 m）
    // 体の長さの上限（追跡戦。m。超えた尾は消える）
    // 体をすべて流体の煙で作る時、胴と尾の煙の源の数（SerpentLook.fluidChunkCount）で届く長さが決まり、
    // 追跡戦の太さでは 70 m ほどです。それより長くしても、見える体は伸びません。
    static constexpr float serpentLength = 100.0f;
    static constexpr float spineSpacing = 1.5f; // 背骨の点の間の下限 (m。体が長い時は、長さ ÷ 点の数まで広げる)
    static constexpr float showLength = 150.0f; // 演出（決まった道筋）の間の体の長さの上限 (m)
    // 追跡戦に入って、体の長さを演出の長さから追跡戦の長さへ縮める秒（尾が追い付く）
    static constexpr float showShrinkSeconds = 4.0f;
    FIELD(float, upRelaxSeconds, 0.8f, "頭の上の向きを、世界の上へ戻すならし（秒。0 は戻さない）",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Group("大蛇の体"))

    FIELD(std::string, showPathFile, "Final/serpent_show_path.csv",
          "演出の道筋の表（Data/ からの場所。列 t,x,y,z。t は Final.Erupt からの秒、位置は舞台の空間）",
          HIKARI::Group("演出の道筋"))
    static constexpr float fallbackCircleRadius = 30.0f; // 表が読めない時：その場で回る輪の半径 (m)
    static constexpr float fallbackCircleSpeed = 20.0f;  // …回る速さ (m/秒)

    static constexpr float chaseCenterX = 0.0f;     // 追跡戦の輪の中心 X（世界。島の真ん中）
    static constexpr float chaseCenterZ = 0.0f;     // 追跡戦の輪の中心 Z（世界）
    static constexpr float chaseRadiusMin = 170.0f; // 輪の水平の半径の下限 (m)
    static constexpr float chaseRadiusMax = 320.0f; // 輪の水平の半径の上限 (m)
    // 輪の高さの下限（世界の Y。雲海の雲の頂より上にすると、体が雲に埋もれない）
    static constexpr float chaseHeightMin = 3450.0f;
    static constexpr float chaseHeightMax = 3505.0f; // 輪の高さの上限（世界の Y）
    // 大蛇の蛇行の振れ幅 (m。輪から左右へ。プレイヤーの道は輪の真上をまっすぐ進むので、体がくねって見える)
    static constexpr float chaseWeaveMeters = 11.0f;
    static constexpr float chaseWeaveWavelength = 120.0f; // 大蛇の蛇行の 1 周期の長さ (m)
    static constexpr int chaseLoopSeed = 7;               // 輪の起伏の形の種（同じ種なら同じ輪）
    // 頭が狙う、道の先の点までの長さ (m。長いほど蛇行を内側へ切って、振れ幅が小さくなる)
    static constexpr float chaseLookAheadMeters = 18.0f;
    static constexpr float chaseTurnDegreesPerSecond = 75.0f; // 頭が向きを変えられる速さ（度/秒）

    FIELD(float, chaseFleeSpeedStart, 32.0f,
          "逃げる速さの上限：追い始め (m/秒。筋斗雲のブースト 32 と同じくらいにすると、始めは付いて行くのがやっとで、"
          "疲れるにつれて差が詰まる。下げるほど、早く追い付ける)",
          HIKARI::Range(1.0f, 200.0f), HIKARI::Group("追跡戦の速さ"))
    FIELD(float, chaseFleeSpeedEnd, 10.0f,
          "逃げる速さの上限：疲れ切った時 (m/秒。筋斗雲の巡航 16 より遅くすると、ブーストしなくても追い付ける)",
          HIKARI::Range(1.0f, 200.0f))
    // 追う段に入ってから、上限が追い始めから疲れ切った時まで下がる秒（付いて来ていなくても下がる。
    // 追い付くまでの長さは、ほぼこれで決まる）
    static constexpr float chaseTireSeconds = 8.0f;
    // 保つ距離とのずれを速さへ足す強さ（1/秒。速さ＝プレイヤーが頭へ近づく速さ＋強さ×（保つ距離 − 今の距離）。
    // 上限までしか出せないので、上限が下がると近づける）
    static constexpr float chaseSpeedGain = 0.6f;
    // 大蛇の速さの下限 (m/秒。プレイヤーが止まっている・遠い間は、これで待つ)
    static constexpr float chaseMinSpeed = 8.0f;
    // 大蛇が速さを変えられる強さ (m/秒²。演出の速さから下げる時も)
    static constexpr float chaseSpeedChangePerSecond = 25.0f;
    // 保つ距離：追い始め (m。プレイヤーから頭まで。体の長さと同じくらいだと、尾の所から追う)
    static constexpr float chaseStartGap = 100.0f;
    // 保つ距離：疲れ切った時 (m。疲れるほど、こちらへ寄る。追い付いたと数える距離より短くすると、
    // 疲れ切る頃には大蛇の方から追い付かせる)
    static constexpr float chaseNearGap = 8.0f;
    // 保つ距離よりこれ以上離れている間は、付いて来ていない扱い (m。攻撃をしない。疲れは進む)
    static constexpr float chaseFollowSlack = 60.0f;
    static constexpr float chaseCatchDistance = 45.0f;    // 頭までの距離がこれ以下になったら、追い付いた（勝ち。m）
    static constexpr float chaseCaughtFadeSeconds = 2.5f; // 追い付いた後、大蛇が消えていく秒
    // 始めの段（攻撃しないで待つ）の秒の上限。プレイヤーが付いて来なくても、これで追う段へ進む
    static constexpr float chaseOpeningMaxSeconds = 3.0f;
    // 追う段がこの秒続いても追い付かれていなければ、逃げるのをやめて大蛇の方からプレイヤーへ来る（止まっているプレイヤ
    // ーでも終わる）
    static constexpr float chaseForceSeconds = 10.0f;
    // …来る時の速さ（m/秒。筋斗雲のブースト 32 より速くして、逃げるプレイヤーにも追い付く）
    // 見た目（SerpentLook）の fluidBodyMaxSpeed に近づくと、体を流体の煙で作れなくなります。それより遅くします。
    static constexpr float chaseForceSpeed = 40.0f;
    static constexpr float chaseForceAbove = 6.0f; // …来る時に狙う所の、プレイヤーからの高さ (m。頭の上をかすめて来る)
    // プレイヤーが進む先のこの道のりより近くに回り込んだら、向きを変えて逆へ逃げる (m)
    static constexpr float chaseReverseAhead = 220.0f;
    static constexpr float chaseReverseCooldown = 6.0f; // …向きを変えた後、次に変えられるまでの秒
    // …疲れの進み（0〜1）がこれを超えたら、もう向きを変えない（逃げ回らずに追い付かせる）
    static constexpr float chaseReverseUntilProgress = 0.0f;
    // プレイヤーがこの距離より近いと、反対側へよける (m。近いほど大きく。疲れるほど小さく、疲れ切るとよけない)
    static constexpr float chaseEvadeRange = 140.0f;
    static constexpr float chaseEvadeSide = 15.0f;     // …左右へよける量の上限 (m。道筋から外す)
    static constexpr float chaseEvadeUp = 8.0f;        // …上下へよける量の上限 (m)
    static constexpr float chaseEvadeSeconds = 1.2f;   // …よける量のならし（秒）
    static constexpr float chaseWaitDistance = 150.0f; // プレイヤーがこれより離れたら、下限の速さへ落として待つ (m)
    // これより離れたら、輪を外れてプレイヤーの前の輪の点へ戻る (m。待つ距離まで近づくか、その点に着いたら輪へ戻る。
    // 演出の終わりに遠くにいる時も、まずこれで戻って来る)
    static constexpr float chaseReturnDistance = 220.0f;
    // …戻る間の速さの上限 (m/秒。着くまでに下限の速さへ落とし切れるよう、近づくと自分で落とす)
    // 見た目（SerpentLook）の fluidBodyMaxSpeed に近づくと、体を流体の煙で作れなくなります。それより遅くします。
    static constexpr float chaseReturnSpeed = 48.0f;

    // 空気の壁：大蛇の道筋（島の周りの輪）から左右へ動ける幅の半分 (m。輪の内側を近道して追えるよう、広く取る)
    static constexpr float wallHalfWidth = 110.0f;
    static constexpr float wallUp = 70.0f;          // 空気の壁：道筋から上へ動ける高さ (m)
    static constexpr float wallDown = 40.0f;        // 空気の壁：道筋から下へ動ける高さ (m。下げすぎると雲海に潜る)
    static constexpr float wallSoftMeters = 10.0f;  // 空気の壁：壁の手前で、外向きの速さを弱め始める距離 (m)
    static constexpr float wallReturnSpeed = 20.0f; // 空気の壁：壁の外にいる時に、中へ戻す速さの上限 (m/秒)

    static constexpr float chaseFirstAttackSeconds = 2.0f; // 追う段に入ってから最初の攻撃までの秒
    FIELD(float, attackIntervalFar, 3.0f, "攻撃の間の秒：追い始め（頭が遠い）", HIKARI::Range(0.5f, 60.0f),
          HIKARI::Group("攻撃の間合い"))
    FIELD(float, attackIntervalNear, 2.4f, "攻撃の間の秒：頭のすぐ後ろ（近づくほど、こちらへ寄る）",
          HIKARI::Range(0.5f, 60.0f))
    static constexpr float attackIntervalJitter = 0.25f; // …その秒を前後へ揺らす割合
    static constexpr int attackSeed = 20261205;          // 攻撃の選び方の種（同じ種なら同じ並び）
    // 追い上げの割合がこれを超えたら、中盤の攻撃（続けて来る幕・追う雷）
    static constexpr float attackMidProgress = 0.33f;
    static constexpr float attackNearProgress = 0.66f; // …これを超えたら、終盤の攻撃（縦と横の雷が同時）
    static constexpr float attackMistChance = 0.0f;    // 霧の塊を選ぶ割合（残りは雷。続けては選ばない）
    // 霧の量がこの割合（容量に対して）より少ないと、次は必ず霧
    static constexpr float attackMistGuaranteeFraction = 0.0f;
    FIELD(bool, chaseHitsCanKill, false,
          "追跡戦の雷・霧で倒れる（切ってあると、雲に乗っている間は HP が 1 残る。仕上げの見せ場なので、入れない限り"
          "倒れない）")

    static constexpr int boltLanes = 7;              // 縦の雷の列の数（真ん中の列が、出した時のプレイヤーの所）
    static constexpr float boltLaneSpacing = 6.0f;   // 縦の雷の列の間 (m)
    static constexpr int boltLevels = 3;             // 横の雷の段の数（真ん中の段が、出した時のプレイヤーの高さ）
    static constexpr float boltLevelSpacing = 4.5f;  // 横の雷の段の間 (m)
    static constexpr float boltHalfWidth = 2.3f;     // 縦の雷が当たる幅の半分（雷の線から左右へ。m）
    static constexpr float boltHalfHeight = 1.6f;    // 横の雷が当たる高さの半分（雷の線から上下へ。m）
    static constexpr float boltChargeSeconds = 1.4f; // 予兆の秒：追い始め（この後に落ちる。その間に列・段から外れる）
    static constexpr float boltChargeNearSeconds = 1.05f; // 予兆の秒：頭のすぐ後ろ（近づくほど、こちらへ寄る）
    static constexpr float boltLockSeconds = 0.2f;        // 落ちるこの秒前から、雷の位置を動かさない
    static constexpr float boltStrikeSeconds = 0.1f;      // 落ちた光の秒（当たりは落ちた tick に 1 度だけ）
    static constexpr float boltFadeSeconds = 0.5f;        // 残る光の秒
    static constexpr float boltSweepGapSeconds = 0.55f;   // 続けて来る幕・追う雷の、1 つずつの間の秒
    static constexpr float boltAboveMeters = 60.0f;       // 縦の雷を、プレイヤーの高さから上へ伸ばす長さ (m)
    static constexpr float boltBelowMeters = 50.0f;       // 縦の雷を、プレイヤーの高さから下へ伸ばす長さ (m)
    static constexpr float boltSideMeters = 55.0f;        // 横の雷を、プレイヤーの所から左右へ伸ばす長さ (m)
    FIELD(float, boltDamage, 8.0f, "威力", HIKARI::Range(0.0f, 200.0f), HIKARI::Group("雷"))
    // 当てた時に、大蛇の逃げる速さの上限が戻る分 (m/秒。その分、追い付くのが遅れる。0 は戻さない)
    static constexpr float boltRecoverSpeed = 0.0f;
    static constexpr float boltChargeFallSeconds = 0.3f; // 落ちた後、溜めの光（charge）が 0 へ戻る秒
    static constexpr float boltHitSlowSeconds = 0.25f;   // 当たった後、雲が遅くなる秒（雲からは落ちない）
    static constexpr float boltHitSpeedScale = 0.85f;    // …その間の、雲の速さの倍率

    static constexpr int mistCountMin = 2;              // 霧：一度に吐く数の下限
    static constexpr int mistCountMax = 3;              // 霧：一度に吐く数の上限
    static constexpr float mistRadius = 2.2f;           // 霧：塊の半径 (m)
    static constexpr float mistMeetSeconds = 3.0f;      // 霧：吐かれてから、プレイヤーとすれ違うまでの秒
    static constexpr float mistMeetStepSeconds = 0.45f; // 霧：2 つ目からの塊は、この秒ずつ後ですれ違う
    // 霧：吐く所の、プレイヤーの前への長さの上限 (m。頭がこれより遠い時は体から吐く)
    static constexpr float mistSpawnAheadMax = 120.0f;
    static constexpr float mistSettleShare = 0.7f; // 霧：すれ違うまでの道のりのこの割合で、すれ違う列・段に着く
    static constexpr float mistPassMeters = 14.0f; // 霧：吸われずに、プレイヤーの後ろへこれだけ過ぎたら薄れて消える (m)
    static constexpr float mistPullSeconds = 0.35f; // 霧：吸い込みに捕まってから入りきるまでの秒
    static constexpr float mistSmoke = 20.0f;       // 霧：吸った時に増える霧の量
    // 霧：吸った時に、大蛇の逃げる速さの上限が下がる分 (m/秒。吸うほど早く追い付ける)
    static constexpr float mistTireSpeed = 3.0f;
    FIELD(float, mistDamage, 4.0f, "霧：吸わずに当たった時の威力（雲からは落ちない）", HIKARI::Range(0.0f, 100.0f),
          HIKARI::Group("霧の塊"))
    static constexpr float mistCatchRange = 12.0f; // 霧：ひょうたんの口から捕まえられる距離 (m)
    // 霧：捕まえられる扇の片側の角度（度。ひょうたんの向きから左右へ。高さの差は問わない）
    static constexpr float mistCatchFanDegrees = 80.0f;
    // 霧：真上・真下の扱いにする水平の距離 (m)。この内側の塊は、向きに関係なく捕まえられる
    static constexpr float mistCatchOverheadMeters = 2.5f;
    static constexpr float mistPlayerRadius = 1.0f;    // 霧：プレイヤーに当たる半径（塊の半径に足す。m）
    static constexpr float mistBurstSeconds = 0.35f;   // 霧：弾けた塊を残す秒
    static constexpr float mistFadeSeconds = 0.6f;     // 霧：薄れて消える秒
    static constexpr float mistHitSlowSeconds = 0.15f; // 霧：当たった後、雲が遅くなる秒
    static constexpr float mistHitSpeedScale = 0.8f;   // …その間の、雲の速さの倍率

    static constexpr float absorbCatchSeconds = 2.2f; // 吸い込み：尾の先が渦に巻かれて口に届くまでの秒（捕まる）
    static constexpr float absorbSeconds = 5.4f;   // 吸い込み：尾の先が口に届いてから、頭が入りきるまでの秒（引き込む）
    static constexpr int absorbYanks = 4;          // 吸い込み：引き込む回数（1 回ごとに、こらえてから一気に引かれる）
    static constexpr float absorbYankHold = 0.38f; // …1 回のうち、こらえている間の割合（残りの間に一気に引かれる）
    // …後の回ほど長く引かれる度合い（0 で毎回同じ長さ。1 で、2 回目は 2 倍・3 回目は 3 倍）
    static constexpr float absorbYankGrowth = 0.1f;
    static constexpr float absorbStretchScale = 0.6f; // …一気に引かれている間の、引き伸ばされた体の太さ（倍率）
    // 吸い込み：体が口へ滑る速さの上限 (m/秒。60 を超えると、流体の煙が丸い玉の列になる)
    static constexpr float absorbMaxSpeed = 50.0f;
    static constexpr float absorbFunnelLength = 30.0f;     // 吸い込み：口の前の渦の長さ（口から外へ。m）
    static constexpr float absorbFunnelRadius = 11.0f;     // 吸い込み：渦のいちばん外の半径 (m)
    static constexpr float absorbFunnelTurns = 1.1f;       // 吸い込み：渦を巻く回数
    static constexpr float absorbThrashMeters = 5.5f;      // 吸い込み：もがいて体を振る幅（頭の側でいちばん大きい。m）
    static constexpr float absorbThrashWavelength = 46.0f; // …振れの波の 1 つの長さ (m)
    static constexpr float absorbThrashSeconds = 1.5f;     // …1 往復の秒
    // 吸い込み：頭が口までこの長さに近づいたら、頭と体を細くし始める (m。口へ絞り込まれて入る)
    static constexpr float absorbShrinkMeters = 26.0f;
    static constexpr float absorbShrinkScale = 0.3f; // …口へ入る時の太さ（倍率）

    static constexpr float arenaCenterX = 6.0f;  // 島の上の戦い：頭が回る外周の中心 X（世界。島の真ん中）
    static constexpr float arenaCenterZ = 11.0f; // …中心 Z（世界）
    FIELD(bool, arenaParkCloud, true,
          "島の上の戦いの間、乗っていない筋斗雲の流体の域を止める（域の数と GPU を空け、輪の壁の煙の域に回す）",
          HIKARI::Tip("戦いが終わる（島の上の戦いでなくなる）と、筋斗雲の部品の cloudKeepAlive どおりに出し直します。"
                      "出し直す瞬間の重さは、止めの一撃の止め（ヒットストップ）の間に入ります。"),
          HIKARI::Group("島の上の戦い"))
    FIELD(float, arenaRadius, 72.0f, "頭が回る外周の半径 (m。島の縁は中心から 80〜90 m ほど。縁の内側の空を回る)",
          HIKARI::Range(10.0f, 600.0f))
    FIELD(float, arenaHeight, 3416.0f, "頭が回る高さ（世界の Y。島の地面は 3400〜3404 ほど）",
          HIKARI::Range(-10000.0f, 10000.0f))
    static constexpr float arenaBobMeters = 4.0f;        // …上下のうねりの幅 (m)
    static constexpr float arenaBobWavelength = 110.0f;  // …上下のうねりの 1 周期の長さ (m。外周の上の道のり)
    static constexpr float arenaWeaveMeters = 6.0f;      // …内外へのうねりの幅 (m。体の長さの 0.03〜0.1 倍が蛇らしい)
    static constexpr float arenaWeaveWavelength = 70.0f; // …内外へのうねりの 1 周期の長さ (m。体の長さの 0.4〜0.7 倍)
    FIELD(float, arenaEdgeMeters, 80.0f, "島の縁（外周の中心からの水平の距離。m。ブレス・突進・噛みつきが縁を測る）",
          HIKARI::Range(5.0f, 600.0f))
    FIELD(float, arenaSpeed, 18.0f, "外周を回る速さ (m/秒)", HIKARI::Range(1.0f, 50.0f))
    static constexpr float arenaAcceleration = 12.0f;         // 速さを変えられる強さ (m/秒²)
    static constexpr float arenaLength = 88.0f;               // 島の上の戦いの体の長さ (m)
    static constexpr float arenaLookAheadMeters = 16.0f;      // 頭が狙う、外周の上の先の点までの道のり (m)
    static constexpr float arenaTurnDegreesPerSecond = 70.0f; // 頭が向きを変えられる速さ（度/秒）
    // 外周からこれより離れている間は、戻る速さで外周へ向かう (m。入りの演出の終わりに空にいる時など)
    static constexpr float arenaReturnDistance = 30.0f;
    // …戻る速さ (m/秒)
    // 見た目（SerpentLook）の fluidBodyMaxSpeed に近づくと、体を流体の煙で作れなくなります。それより遅くします。
    static constexpr float arenaReturnSpeed = 40.0f;
    FIELD(float, arenaHealth, 2400.0f, "HP（ひょうたんの弾 1 発は 120 ほど）", HIKARI::Range(1.0f, 100000.0f))
    static constexpr float arenaHeadHitRadius = 4.5f; // 頭の当たりの半径 (m。見えている頭の真ん中から)
    FIELD(float, arenaFaceMeters, 8.0f,
          "見えている頭（煙の頭）の真ん中：頭の位置（首の付け根）から、見る向きへの距離 (m)。頭の当たりの球・ロックオンの"
          "狙い・命中の光を、ここに置く（見た目の頭の置き方 SerpentLook の coreModelForward と合わせる）",
          HIKARI::Range(0.0f, 30.0f))
    FIELD(float, arenaSnoutMeters, 11.5f, "…口先までの距離 (m)。噛みつき・突進の当たりと、吐く煙の出どころ",
          HIKARI::Range(0.0f, 30.0f))
    static constexpr float arenaBodyHitScale = 1.0f;     // 胴の当たりの半径（体の太さに掛ける倍率。0 で胴に当たらない）
    static constexpr float arenaBodyHitLength = 90.0f;   // 胴の当たりがある長さ（頭の後ろから m。尾の先は細いので外す）
    static constexpr float arenaBodyDamageShare = 0.25f; // 胴に当たった時の威力の割合（頭は満額）
    FIELD(float, arenaStrongHeadGuardScale, 0.35f,
          "隙の外で、強い弾（目覚めた砲撃）が頭に当たった時の威力の倍率（胴の割合より少し大きくして、頭を狙う価値を出す。"
          "隙の間の頭は満額のまま）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(int, arenaHeadHitsToDown, 4,
          "頭にこの回数当てると崩れる（決まるのは、いまの動きが終わってから。崩れに入ると数え直す）",
          HIKARI::Range(1, 50))
    FIELD(float, arenaGuardDamageScale, 0.25f,
          "隙の外で頭に当たった時の威力の倍率（隙＝噛みつきが刺さってもがく間・崩れ・ブレスを吐き終えた後・逆吸い）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("隙の外の命中は、崩れの数えに入らず、頭ものけぞりません。1 にすると、いつ当てても同じ威力です"
                      "（崩れの数えは、隙の間の命中だけ）。"))
    static constexpr float arenaDownSeconds = 5.0f; // 崩れ：崩れてから外周へ戻り始めるまでの秒（伏せに落ちる間を含む）
    // 崩れ：伏せる所（頭がいた所から、島の中心へ m。島の縁は中心から 75〜92 m）
    static constexpr float arenaDownInward = 25.0f;
    static constexpr float arenaDownLift = 3.4f;              // 崩れ：伏せた頭の中心の、地面からの高さ (m)
    static constexpr float arenaDownFallbackHeight = 3403.0f; // 崩れ：地面が見つからない時の、地面の高さ（世界の Y）
    static constexpr float arenaDownSpeed = 26.0f;            // 崩れ：伏せる所へ落ちる速さ (m/秒)
    static constexpr float arenaFleeSpeed = 45.0f;            // HP が空：空へ逃げる速さ (m/秒)
    static constexpr float arenaFleeClimb = 2.0f;             // …逃げる向きの、上向きの割合（外向き 1 に対して）
    static constexpr float swayMaxSpeed = 50.0f;   // 島の上の戦い：頭の速さの上限 (m/秒。流体の煙が玉にならない速さ)
    static constexpr float swaySideMeters = 7.0f;  // 体を伝う横の波の幅（尾の端。m。体の長さの 0.03〜0.1 倍）
    static constexpr float swayUpMeters = 2.5f;    // …縦の波の幅（尾の端。m）
    static constexpr float swayWavelength = 65.0f; // …波 1 つの長さ (m。体の長さの 0.4〜0.7 倍)
    FIELD(
        float, swaySlip, 1.0f,
        "…頭が進んだ道のり ÷ 波が尾へ流れた長さ（1 で波が地面に止まり、体は頭の通った道をそのままなぞる）",
        HIKARI::Range(0.2f, 1.5f),
        HIKARI::Tip("1 のとき、体のどの所も同じ道を通るので、前の節が置いた煙の中を後ろの節が通り、煙の体が乱れません。"
                    "1 より小さいほど波が地面に対して後ろへ流れ、節が横へ滑って煙を体の外へ散らします。"),
        HIKARI::Group("島の上の戦いの体の動き"))
    FIELD(float, swayIdleSpeed, 2.0f, "…止まっている時も波が流れる速さ (m/秒。大きいと止まった体が横へ滑り、煙が散る)",
          HIKARI::Range(0.0f, 60.0f))
    // …頭の後ろの、波を入れない首の長さ (m。首が波を吸い取り、頭は揺れない)
    static constexpr float swayNeckMeters = 10.0f;
    static constexpr float swayHeadShare = 0.3f; // …首のすぐ後ろの波の幅（尾の端に対する割合。尾ほど大きく揺れる）
    // 波の一押しごとの速さの伸び（巡航の速さに対する割合。0 で一定の速さ）
    static constexpr float swaySurgeShare = 0.25f;
    static constexpr float swayFaceSeconds = 0.5f; // 頭の向きが見る点を追う秒（大きいほどゆったり）
    // 頭の向きが、進む向きから外れてよい角（度。首が曲がる量。大きいと頭の煙と胴の煙の継ぎ目が開く）
    static constexpr float swayFaceMaxDegrees = 35.0f;
    static constexpr float swayWatchRange = 160.0f; // この距離より近いプレイヤーを見続ける (m。遠ければ進む向きを見る)
    static constexpr float swayBankScale = 1.0f;    // 曲がる時に内側へ傾く強さ（横の加速度から決まる傾きに掛ける倍率）
    static constexpr float swayBankMaxDegrees = 35.0f; // …傾きの上限（度）
    static constexpr float swayBankSeconds = 0.4f;     // …傾きが追い付く秒
    FIELD(float, swayRecoilDegrees, 18.0f, "頭に当たった時、頭がのけぞる角（度。大きいと頭の煙が振り回されて乱れる）",
          HIKARI::Range(0.0f, 90.0f))
    FIELD(float, swayRecoilRiseSeconds, 0.18f, "…頭が反り切るまでの秒（短いと頭の煙が一瞬で回り、ちらついて見える）",
          HIKARI::Range(0.02f, 2.0f))
    FIELD(float, swayRecoilMeters, 1.5f,
          "…のけぞりの波の幅 (m。首から尾へ伝わる。大きいと胴の煙の源が上下へ振られ、煙が体の外へ散る)",
          HIKARI::Range(0.0f, 30.0f))
    static constexpr float swayRecoilSpeed = 50.0f;  // …のけぞりの波が尾へ伝わる速さ (m/秒)
    static constexpr float swayRecoilSeconds = 1.2f; // …のけぞりが収まる秒（頭が戻り、波が弱まる）
    FIELD(float, groundFirstSeconds, 2.8f, "島の上の戦いの技：戦いに入ってから最初の技までの秒", HIKARI::Range(0.0f, 30.0f),
          HIKARI::Group("島の上の戦いの技"),
          HIKARI::Tip("技の流れは決まっています：外周を回りながら煙火弾を吐き（吸える煙を渡す）、吐き終えたら突き"
                      "（噛みつきか突進）を出し、また外周へ戻ります。予告は大蛇の体だけで見せます（地面・画面には"
                      "出しません）。地面には潜りません。頭に決めた回数当てると、いまの技が終わってから崩れます。"))
    FIELD(float, groundIntervalSeconds, 2.4f, "…突きが終わってから、次の煙火弾までの秒", HIKARI::Range(0.2f, 30.0f))
    FIELD(float, groundIntervalJitter, 0.25f, "…その秒のばらつき（割合）", HIKARI::Range(0.0f, 0.9f))
    FIELD(float, groundAfterDownSeconds, 1.5f, "…崩れから戻った後、次の技までの秒", HIKARI::Range(0.0f, 30.0f))
    FIELD(int, groundBombVolleys, 1, "…突き（噛みつき・突進）の前に、外周を回りながら煙火弾を吐く回数", HIKARI::Range(1, 4))
    FIELD(float, groundStrikeAfterSeconds, 1.0f, "…煙火弾を吐き終えてから、突きを出すまでの秒", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Tip("短いほど、落ちた煙を吸うか、突きをよけるかを選ばせます。"))
    FIELD(float, groundBiteShare, 0.5f, "…突きのうち、噛みつきを選ぶ割合（残りは突進。同じ突きは 2 回までしか続けない）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(int, groundRoarEvery, 2,
          "…突きをこの回数出すたびに、煙火弾の代わりに「咆哮と追う雷」を 1 度出す（0 で出さない。最初の 1 度は 1 回少ない）",
          HIKARI::Range(0, 10))
    FIELD(int, groundBoltCountMin, 3, "落雷：1 列に落ちる本数の下限", HIKARI::Range(1, 8))
    FIELD(int, groundBoltCountMax, 5, "…本数の上限", HIKARI::Range(1, 8))
    FIELD(float, groundBoltSpacing, 7.0f, "…1 列の中の間 (m)", HIKARI::Range(1.0f, 40.0f))
    FIELD(float, groundBoltCallSeconds, 1.0f,
          "…予備：体が光り、プレイヤーの頭上の雲が内から光り始めてから、最初の先導が出るまでの秒", HIKARI::Range(0.1f, 5.0f))
    FIELD(float, groundBoltLeaderSeconds, 0.2f, "…先導（雲から伸びる細い放電）が出てから落ちるまでの秒",
          HIKARI::Range(0.02f, 2.0f))
    FIELD(float, groundBoltLead, 0.6f, "…列の中心を、プレイヤーの動く先へ寄せる割合（最初の 1 本が落ちるまでの秒に掛ける）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, groundBoltGapSeconds, 0.12f, "…1 列の中で、次の 1 本が落ちるまでの秒", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, groundBoltHitRadius, 2.8f, "…当たる半径（落ちた所からの水平の距離。m）", HIKARI::Range(0.3f, 20.0f))
    FIELD(float, groundBoltDamage, 18.0f, "…威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, groundBoltHeight, 70.0f, "…雷が出る雲の、地面からの高さ (m)", HIKARI::Range(10.0f, 400.0f))
    FIELD(float, groundBoltBurst, 3.0f, "…落ちた所で弾ける放電の大きさ (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(int, groundCloudFlashes, 4, "…予備の間に雲の中で光る回数（落ちない雷）", HIKARI::Range(0, 12))
    FIELD(float, groundCloudSpread, 22.0f, "…雲の中で光る雷の長さ (m)", HIKARI::Range(1.0f, 120.0f))
    FIELD(int, groundMistCountMin, 3, "煙火弾：吐く数の下限", HIKARI::Range(1, 4))
    FIELD(int, groundMistCountMax, 4, "…吐く数の上限", HIKARI::Range(1, 4))
    FIELD(float, groundMistSwellSeconds, 0.8f, "…予備：口の前に煙が溜まってふくらむ秒", HIKARI::Range(0.1f, 5.0f))
    FIELD(float, groundMistGapSeconds, 0.4f, "…続けて吐く間の秒", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, groundMistFlightSeconds, 1.6f, "…吐いてから落ちるまでの秒", HIKARI::Range(0.3f, 5.0f))
    FIELD(float, groundMistArcHeight, 14.0f, "…弧の高さ（2 点を結ぶ線から上へ。m）", HIKARI::Range(0.0f, 80.0f))
    FIELD(float, groundMistRadius, 2.6f, "…玉の半径 (m)", HIKARI::Range(0.3f, 10.0f))
    FIELD(float, groundMistSpread, 5.0f, "…落ちる所のばらつき（プレイヤーのいた所のまわり。m）", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, groundMistMaxSpeed, 40.0f, "…玉が飛ぶ速さの上限 (m/秒。遠くから吐く時は、飛ぶ秒を延ばしてこの速さに収める)",
          HIKARI::Range(5.0f, 200.0f))
    FIELD(float, groundMistLead, 0.5f, "…落ちる所を、プレイヤーの動く先へ寄せる割合（飛ぶ秒に掛ける）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, groundMistMouth, 1.5f, "…口先から、煙が溜まる所までの長さ (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, groundMistSmoke, 25.0f, "…吸った時に増える霧の量（1 発分）", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, groundMistDamage, 12.0f, "…当たった時の威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, groundMistHitRadius, 1.1f,
          "…飛んでいる玉が体に当たる半径 (m。見えている炎の芯の大きさ。大きいと、頭の上で弾けたのに当たったことになる)",
          HIKARI::Range(0.1f, 6.0f))
    FIELD(float, groundMistSplashRadius, 3.5f, "…地面で弾けた時に当たる半径 (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, groundMistPoolRadius, 2.4f,
          "…着弾した所に残す火の半径 (m。場の燃える地面。吸うと霧になる。0 で残さない)", HIKARI::Range(0.0f, 12.0f))
    FIELD(float, groundMistPoolSeconds, 10.0f, "…残した火が燃え続ける秒", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, groundMistTrauma, 0.3f, "…着弾の揺れの強さ（すぐそばで。0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, groundMistTraumaMeters, 22.0f, "…これより遠くの着弾は揺らさない (m)", HIKARI::Range(1.0f, 200.0f))
    FIELD(float, groundFireBlastRadius, 0.9f,
          "場に足す煙と火（煙火弾の着弾・噛みつきの叩きつけ・突進の通り道）：火球の半径 (m)",
          HIKARI::Range(0.3f, 12.0f),
          HIKARI::Tip(
              "燃える地面の部品（BurnField）を通して、場の火の域（ArenaFireField）と場の霧の域（ArenaGroundFog）へ"
              "足します。どちらの域も島の真ん中の 88 m 四方だけなので、その外では火も煙も残りません（弾ける"
              "エフェクトだけ）。残した火は、踏むと燃え移り、ひょうたんで吸うと霧になります。"))
    FIELD(float, groundFireBlastSeconds, 0.08f, "…火球へ燃料を入れ続ける秒（長いほど大きく燃え上がる）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, groundFireFillSeconds, 0.25f, "…残した火の上へ、始めに燃料を撒く秒（火がすぐ立つ。0 で撒かない）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, groundSmokeReach, 5.5f, "…弾けた所から、煙が地を這って輪に広がる長さ (m)", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, groundSmokeSeconds, 0.9f, "…その輪の上へ、場の霧の煙を足し続ける秒", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, groundSmokeGapSeconds, 0.034f, "…煙の塊を足す間の秒（短いほど濃い）", HIKARI::Range(0.016f, 2.0f))
    FIELD(float, groundSmokeRadius, 0.9f, "…煙の塊 1 つの半径 (m。大きいと、つるりとした球に見える)",
          HIKARI::Range(0.3f, 10.0f))
    FIELD(float, groundBiteApproachSpeed, 42.0f, "噛みつき：構える所へ寄る速さ (m/秒)", HIKARI::Range(1.0f, 50.0f))
    FIELD(float, groundBiteApproachSeconds, 3.5f, "…寄る秒の上限（着かなくてもここで構える）", HIKARI::Range(0.2f, 10.0f))
    FIELD(float, groundBiteReach, 10.0f, "…構える所：口先の、プレイヤーからの水平の距離 (m)", HIKARI::Range(2.0f, 120.0f))
    FIELD(float, groundBiteRearHeight, 8.0f, "…構える所の、地面からの高さ (m)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, groundBiteNeckMeters, 42.0f,
          "…首の長さ (m。頭のすぐ後ろのこの長さが、構える間は S 字にたわみ、飛びかかる時に伸びる)",
          HIKARI::Range(8.0f, 120.0f),
          HIKARI::Tip("体の長さの 3 分の 1 ほどが蛇らしい長さです。構える間に頭が下がる長さと上がる高さの分だけ、首が"
                      "たわみます。飛びかかって首が伸び切ると、胸が引きずられて胴がついて来ます。"))
    FIELD(float, groundBiteCoilSeconds, 0.9f, "…予備：首をもたげて引く秒", HIKARI::Range(0.1f, 5.0f))
    FIELD(float, groundBiteRearMeters, 10.0f, "…引く間に頭が後ろへ下がる長さ (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, groundBiteRearRise, 8.0f, "…引く間に頭が上がる高さ (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, groundBiteHoldSeconds, 0.25f, "…引き切ってから飛びかかるまで、構えたまま止まる秒（終わりに小さく震える）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, groundBiteNeckLift, 1.2f, "…構えた首が上へたわむ強さ（0 で前後へだけ。1 で 45 度ほど上へ起こす）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, groundBiteNeckSide, 0.5f, "…構えた首が横へ逃げる強さ（S 字。噛みつきごとに左右が変わる）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, groundBiteTrackDegrees, 70.0f, "…構える間に、頭がプレイヤーの方へ向き直る速さ（度/秒）",
          HIKARI::Range(0.0f, 360.0f))
    FIELD(float, groundBiteLungeSpeed, 58.0f, "…飛びかかる速さの上限 (m/秒)", HIKARI::Range(5.0f, 120.0f),
          HIKARI::Tip("頭だけが速く動きます（首が伸び切るまで、胴は付いて来ません）。60 m/秒を超えると、頭の煙の域の動きを"
                      "エンジンが打ち消さなくなり、超える瞬間と止まる瞬間に頭の煙が跳びます。"))
    FIELD(float, groundBiteLungeAcceleration, 1600.0f,
          "…飛びかかる時の速さの上げ方 (m/秒²。大きいほど、止まった所から一気に出る)", HIKARI::Range(10.0f, 4000.0f))
    FIELD(float, groundBiteOvershoot, 3.0f, "…プレイヤーのいた所の先まで飛びかかる長さ (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, groundBiteHitRadius, 4.5f, "…飛びかかる頭が当たる半径 (m)", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, groundBiteDamage, 40.0f, "…威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, groundBiteKnockback, 12.0f, "…吹き飛ばす距離 (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, groundBiteSurgeMeters, 5.0f,
          "…刺さった後、体が勢いで後ろから押し上がる長さ (m。首が詰まって盛り上がる)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, groundBiteSurgeSeconds, 0.7f, "…押し上がる秒", HIKARI::Range(0.05f, 5.0f))
    FIELD(float, groundBiteStuckSeconds, 2.2f, "…叩きつけた頭が地面に伏せて、起きようともがいている秒（主な撃ちどころ）", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, groundBiteTugSeconds, 0.85f, "…もがき：頭を抜こうとして引く 1 回の秒", HIKARI::Range(0.2f, 5.0f))
    FIELD(float, groundBiteTugMeters, 1.2f, "…1 回に引く長さ (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, groundBiteTugDegrees, 9.0f, "…引く間に頭を左右へ振る角（度）", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, groundBiteFreeSeconds, 1.2f, "…頭を引き抜く秒", HIKARI::Range(0.05f, 5.0f))
    FIELD(float, groundBiteFreeMeters, 9.0f, "…引き抜いた頭が上がる高さ (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, groundBiteFreeBack, 16.0f, "…引き抜いた頭が、飛びかかった向きの逆へ下がる長さ (m)",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, groundBiteShakeSeconds, 0.8f, "…引き抜いた後、頭を振って立て直す秒（ここまでが撃ちどころ）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, groundBiteShakeDegrees, 20.0f, "…頭を振る角（度）", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, groundBitePoolRadius, 2.5f, "…叩きつけた所に残す火の半径 (m。場の燃える地面。0 で残さない)",
          HIKARI::Range(0.0f, 15.0f))
    FIELD(float, groundBitePoolSeconds, 9.0f, "…残した火が燃え続ける秒", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, groundContactPad, 1.0f, "体に触れた当たり：体の太さに足す半径 (m。低く通る体・滑る頭)",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, groundContactDamage, 10.0f, "…威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, groundContactKnockback, 5.0f, "…吹き飛ばす距離 (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, groundContactGuardSeconds, 1.2f, "…続けて当てない秒", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, groundContactHeight, 6.0f, "…プレイヤーの足もとからこの高さより低い体だけが当たる (m)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, dashCoilSeconds, 0.85f, "突進：予備。首を引いて、プレイヤーを見据えたまま溜める秒（終わりに小さく震える）",
          HIKARI::Range(0.1f, 5.0f), HIKARI::Group("島の上の戦いの技 2"),
          HIKARI::Tip("外周を回っているその場で構え、地面すれすれへ降りながら一直線に突き抜けます。地面には潜りません。"))
    FIELD(float, dashCoilBack, 9.0f, "…溜める間に頭が後ろへ下がる長さ (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, dashCoilRise, 4.0f, "…溜める間に頭が上がる高さ (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, dashNeckMeters, 36.0f, "…溜める間、首として動かす長さ (m)", HIKARI::Range(5.0f, 100.0f))
    FIELD(float, dashCoilTrauma, 0.22f, "…溜める間の揺れの強さ（そばで。0〜1。だんだん強くなる）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, dashSpeed, 52.0f, "…突き抜ける速さ (m/秒)", HIKARI::Range(5.0f, 58.0f),
          HIKARI::Tip("見た目（SerpentLook）の fluidBodyMaxSpeed に近づくと、体を流体の煙で作れなくなります。"))
    FIELD(float, dashAcceleration, 600.0f, "…飛び出す時の速まり方 (m/秒²。大きいほど、溜めから一気に出る)",
          HIKARI::Range(1.0f, 4000.0f))
    FIELD(float, dashTrackDegrees, 35.0f, "…突き進む間、プレイヤーへ向きを寄せる速さ (度/秒。早くよけても追われる)",
          HIKARI::Range(0.0f, 180.0f))
    FIELD(float, dashLockMeters, 24.0f, "…プレイヤーまでこの距離を切ったら、向きを変えない (m。ここからよけられる)",
          HIKARI::Range(0.0f, 100.0f))
    FIELD(float, dashHeight, 3.6f, "…突き抜ける頭の、地面からの高さ (m。体の半径より少し高いと、腹が地面を擦る)",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, dashPassMeters, 30.0f, "…プレイヤーのいた所を通り過ぎてから、この長さだけ地面すれすれを進んで上がる (m)",
          HIKARI::Range(0.0f, 150.0f))
    FIELD(float, dashTrailMeters, 9.0f, "…地面すれすれを進む間、この長さごとに土くれと煙を上げる (m。0 で上げない)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, dashTrailTrauma, 0.35f, "…土くれを上げるたびの揺れの強さ（すぐそばで。0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, dashBurnWidth, 2.6f, "…地を削った跡に残す火の幅 (m。場の燃える地面。0 で残さない)",
          HIKARI::Range(0.0f, 12.0f))
    FIELD(float, dashBurnSeconds, 7.0f, "…跡の火が燃え続ける秒", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, dashDamage, 35.0f, "…頭が当たった時の威力（体が当たった時は groundContactDamage）", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, dashKnockback, 14.0f, "…頭が当たった時に吹き飛ばす距離 (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, dashHitRadius, 5.0f, "…頭が当たる半径 (m)", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, dashSeconds, 6.0f, "…突き抜ける秒の上限", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, breathStandMeters, 52.0f,
          "ブレス：頭が止まる所の、プレイヤーからの水平の距離 (m。島の中心から見て、プレイヤーの向こう側)",
          HIKARI::Range(10.0f, 150.0f))
    FIELD(float, breathOutside, 20.0f, "…頭が止まる所が、島の縁から外へ出てよい距離 (m。これより外へは出ない)",
          HIKARI::Range(0.0f, 80.0f))
    FIELD(float, breathHeight, 14.0f, "…頭が止まる所の、島の地面からの高さ (m)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, breathMoveSpeed, 32.0f, "…止まる所へ寄る速さ (m/秒)", HIKARI::Range(1.0f, 50.0f))
    FIELD(float, breathMoveSeconds, 4.0f, "…寄る秒の上限", HIKARI::Range(0.5f, 15.0f))
    FIELD(float, breathRearSeconds, 1.4f, "…予備：首をもたげて後ろへ引き、空を仰いで息を吸う秒（頭の火が強まる）",
          HIKARI::Range(0.1f, 5.0f))
    FIELD(float, breathRearMeters, 7.0f, "…首をもたげる高さ (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, breathRearBack, 8.0f, "…頭を後ろへ引く長さ (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, breathHoldSeconds, 0.35f, "…引き切ってから、払い始めの向きを見下ろして止まる秒（終わりに小さく震える）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, breathNeckMeters, 46.0f, "…姿勢で動かす首の長さ (m)", HIKARI::Range(8.0f, 80.0f))
    FIELD(float, breathThrustMeters, 6.0f, "…吐き始めに、頭を前へ突き出す長さ (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, breathDropMeters, 3.0f, "…吐いている間、頭を下げる高さ (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, breathSwingMeters, 5.0f, "…払う向きへ、頭ごと振る幅 (m。真ん中から端まで)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, breathSeconds, 2.5f, "…吐き続ける秒", HIKARI::Range(0.3f, 10.0f))
    FIELD(float, breathSweepDegrees, 70.0f, "…払う角（左右の端から端まで。度）", HIKARI::Range(0.0f, 180.0f))
    FIELD(float, breathRange, 70.0f, "…届く長さ（口から。m。見た目の黒煙の流れが届く長さと合わせる）",
          HIKARI::Range(5.0f, 300.0f))
    FIELD(float, breathDepthMeters, 14.0f,
          "…当たる奥行き：吐いた煙が地面に着く所（吐き始めにプレイヤーがいた距離）の手前と奥へ、この長さまで (m)。"
          "頭の真下へ走り込めば当たらない",
          HIKARI::Range(2.0f, 80.0f))
    FIELD(float, breathHalfAngle, 13.0f, "…当たる幅（吐く向きからの角。度）", HIKARI::Range(1.0f, 60.0f))
    FIELD(float, breathDamage, 7.0f, "…1 回の当たりの威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, breathHitSeconds, 0.35f, "…当たりの間の秒（中にいる間、この間ごとに当たる）", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, breathSmokePerSecond, 22.0f, "…正面で吸っている間、1 秒に増える霧の量", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, breathSmokeMax, 50.0f, "…1 回のブレスで吸える霧の量の上限", HIKARI::Range(0.0f, 500.0f))
    FIELD(float, breathRecoverSeconds, 2.6f,
          "…吐き切って、頭が島の縁の内へ落ちて伏せている秒（隙。終わりに頭を起こして外周へ戻る）", HIKARI::Range(0.3f, 8.0f))
    FIELD(float, breathSagAhead, 16.0f, "…伏せる所：見えている頭の真ん中が、止まっていた所から前（吐いていた側）へ出る長さ (m)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, breathSagInside, 8.0f, "…伏せる所は、島の縁（巻き付いた後は輪）からこの距離より内 (m)",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, breathSagHeight, 3.0f, "…伏せた頭の真ん中の、地面からの高さ (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, breathPuffSeconds, 0.3f, "…見た目：吐く煙の玉を出す間の秒（流体の煙が無い時の目安）", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, breathPuffSpeed, 26.0f, "…煙の玉が進む速さ (m/秒)", HIKARI::Range(1.0f, 50.0f))
    FIELD(float, breathPuffRadius, 3.0f, "…煙の玉の半径 (m)", HIKARI::Range(0.3f, 10.0f))
    FIELD(float, coilAtHealth, 0.5f, "巻き付き：HP がこの割合を切った命中で、島に巻き付く（後半の始まり。0 で巻き付かない）",
          HIKARI::Range(0.0f, 0.95f), HIKARI::Group("島の上の戦いの後半（巻き付き）"),
          HIKARI::Tip("その命中の威力は、この割合で止まります（巻き付く前に倒れない）。巻き付きの間は弾が効きません。"))
    FIELD(float, coilRadius, 55.0f, "…輪の半径（島の中心から。場はこの内側になる。m）", HIKARI::Range(10.0f, 90.0f))
    FIELD(float, coilCircleHeight, 10.0f, "…巻き付いた後、輪の上を回る頭の、地面からの高さ (m。低い空を回る)",
          HIKARI::Range(0.0f, 30.0f))
    FIELD(float, coilSlamHeight, 3.4f, "…叩きつけた時の体の、地面からの高さ (m。体の半径より少し高いと、地面に載る)",
          HIKARI::Range(0.0f, 30.0f))
    FIELD(float, coilSpeed, 22.0f, "…輪を回る速さ (m/秒)", HIKARI::Range(1.0f, 50.0f))
    FIELD(float, coilWeaveMeters, 1.5f, "…輪の上の内外へのうねりの幅 (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, coilBobMeters, 0.6f, "…輪の上の上下のうねりの幅 (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, coilLength, 160.0f, "…巻き付いた後の体の長さ (m)", HIKARI::Range(5.0f, 400.0f))
    FIELD(float, coilRiseSeconds, 2.2f, "…天へ伸びる秒", HIKARI::Range(0.3f, 10.0f))
    FIELD(float, coilRiseSpeed, 40.0f, "…天へ伸びる速さ (m/秒)", HIKARI::Range(1.0f, 60.0f),
          HIKARI::Tip("swayMaxSpeed を超える分は出ません。"))
    FIELD(float, coilRiseAcceleration, 45.0f, "…天へ伸びる時の速さの上げ方 (m/秒²)", HIKARI::Range(1.0f, 400.0f))
    FIELD(float, coilWrapSeconds, 3.0f, "…螺旋を描いて降り、輪に収まるまでの秒", HIKARI::Range(0.5f, 12.0f))
    FIELD(float, coilWrapSpeed, 46.0f, "…降りる頭の速さの目安 (m/秒。螺旋の回る角をこれで決める)",
          HIKARI::Range(5.0f, 60.0f), HIKARI::Tip("流体の煙は頭が 57〜60 m/秒を超えると玉になります。"))
    FIELD(float, coilWrapStartRadius, 20.0f,
          "…降り始めの、中心からの距離の下限 (m。天へ伸びた頭の真下がこれより中心に近い時だけ、ここまで外へ出て降りる。"
          "大きくすると、降り始めに頭がそこまで一気に横へ飛ぶ)",
          HIKARI::Range(10.0f, 300.0f))
    FIELD(float, coilSlamSeconds, 2.8f,
          "…輪に叩きつけてから外周を回り始めるまでの秒（滑って、首をもたげて吠え、静まる間）",
          HIKARI::Range(0.3f, 8.0f))
    FIELD(float, coilSlamTrauma, 0.8f, "…叩きつけた時の揺れの強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, coilSlamStopFrames, 8, "…叩きつけた時のヒットストップ (F)", HIKARI::Range(0, 60))
    FIELD(float, coilRoarAt, 1.45f, "…叩きつけてから吠えるまでの秒", HIKARI::Range(0.0f, 6.0f))
    FIELD(float, coilRoarHeight, 14.0f, "…吠える頭の、地面からの高さ (m)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, coilRoarInside, 10.0f, "…吠える頭の、輪から内への距離 (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(bool, coilWallEnabled, false,
          "…巻き付いた後、輪を壁にする（輪の外へ出られない・触れると当たる・壁から雷が落ちる。切ると、輪はただの回る道）")
    FIELD(float, coilWallRiseSeconds, 1.2f, "…煙の壁が立ち上がる秒", HIKARI::Range(0.05f, 6.0f))
    FIELD(float, coilWallPad, 4.0f, "…壁に触れる所：輪からこの距離だけ内 (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, coilSlamPushInside, 14.0f,
          "…叩きつけの気流でプレイヤーを押し込む所：壁に触れる所からこの距離だけ内 (m)", HIKARI::Range(0.0f, 40.0f),
          HIKARI::Tip("小さいと、戦いに戻った時にカメラが壁の煙の中に入ります。"))
    FIELD(float, coilWallDamage, 6.0f, "…壁に触れた時の威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, coilWallKnockback, 5.0f, "…壁に触れた時に内へ押し返す距離 (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, coilWallGuardSeconds, 1.0f, "…壁の当たりを続けて入れない秒（押し返しは続ける）", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, coilWallBoltMinSeconds, 4.0f, "…壁から内へ雷が落ちる間の秒（下限）", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, coilWallBoltMaxSeconds, 7.0f, "…（上限）", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, coilWallBoltBand, 22.0f, "…壁の雷が落ちる帯の幅（壁から内へ。m。この内にいる時だけ足もとを狙う）",
          HIKARI::Range(2.0f, 60.0f))
    FIELD(float, coilWallBoltDamage, 14.0f, "…壁の雷の威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, coilWallBoltHeight, 10.0f, "…壁の雷が出る高さ（地面から。m）", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, coilWallBoltLeader, 0.4f, "…壁の雷の、光ってから落ちるまでの秒", HIKARI::Range(0.02f, 2.0f))
    FIELD(float, biteDelayedShare, 0.35f, "後半の技：噛みつきのうち、ためを遅らせる割合", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Group("島の上の戦いの後半の技"), HIKARI::Tip("後半（巻き付いた後）だけ出ます。"))
    FIELD(float, biteThunderShare, 0.35f, "…噛みつきのうち、雷の噛みつきの割合", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, biteDelaySeconds, 0.7f, "遅らせた噛みつき：構えきってから飛びかかるまで、さらに待つ秒", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, biteFeintMeters, 1.5f, "…待ち始めに頭を前へ小さく出す長さ (m。誘い)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, runnerSpeed, 24.0f, "雷の噛みつき：地を走る雷の速さ (m/秒)", HIKARI::Range(1.0f, 100.0f))
    FIELD(float, runnerLength, 30.0f, "…走る長さ (m)", HIKARI::Range(1.0f, 120.0f))
    FIELD(float, runnerHitRadius, 1.8f, "…当たる半径（先端から。m）", HIKARI::Range(0.2f, 10.0f))
    FIELD(float, runnerDamage, 15.0f, "…威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, runnerMarkSeconds, 0.18f,
          "…見た目：地を走る雷の節を足す間の秒（短すぎると雷の枠が足りなくなって、ところどころしか出ない）",
          HIKARI::Range(0.02f, 0.5f))
    FIELD(float, runnerChargeSeconds, 0.6f, "…構えの間に体が光り切るまでの秒（予兆）", HIKARI::Range(0.05f, 5.0f))
    FIELD(float, roarStandMeters, 36.0f,
          "咆哮と追う雷：吠える前に、プレイヤーの正面のこの距離まで寄る (m。0 で寄らず、いる所で吠える)",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(float, roarStandHeight, 9.0f, "…寄る所の、プレイヤーの足もとからの高さ (m)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, roarFaceSeconds, 0.6f, "…プレイヤーへ向き直りながら、首をもたげて頭を引く秒（予備）",
          HIKARI::Range(0.05f, 5.0f),
          HIKARI::Tip("外周を回っているその場で向き直って吠え、吠え終えると、足もとへ雷が続けて落ちます。落ちる前に、"
                      "落ちる所の地面が明滅します（見た目の boltWarnEffect）。前半でも後半でも出ます。"))
    FIELD(float, roarHoldSeconds, 1.1f, "…吠えている秒（画面が頭から外へ流れる。見た目の roarBlur…）", HIKARI::Range(0.1f, 5.0f))
    FIELD(float, roarBack, 6.0f, "…向き直る間に頭が後ろへ下がる長さ (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, roarRise, 5.0f, "…向き直る間に頭が上がる高さ (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, roarThrust, 5.0f, "…吠える瞬間に頭を突き出す長さ (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, roarTrauma, 0.6f, "…吠えた瞬間の揺れの強さ（距離に関わらない。0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, chaseCount, 5, "…追う雷：本数", HIKARI::Range(1, 8))
    FIELD(float, chaseCallSeconds, 0.7f, "…吠え終えてから 1 本目が光るまでの秒", HIKARI::Range(0.05f, 5.0f))
    FIELD(float, chaseGapSeconds, 0.9f, "…次の 1 本までの秒", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, chaseLeaderSeconds, 1.0f, "…地面が明滅し始めてから落ちるまでの秒（明滅し始めた時にいた所へ落ちる。前触れの長さ）", HIKARI::Range(0.02f, 2.0f))
    FIELD(float, chaseHitRadius, 2.0f, "…当たる半径 (m。走れば抜けられる広さ)", HIKARI::Range(0.2f, 20.0f))
    FIELD(float, chaseDamage, 16.0f, "…威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, chaseTrauma, 0.5f, "…落ちた時の揺れの強さ（すぐそばで。0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, chaseTraumaMeters, 18.0f, "…これより遠くに落ちた時は揺らさない (m)", HIKARI::Range(1.0f, 200.0f))
    FIELD(float, chasePoolRadius, 0.7f, "…落ちた所に残す火の半径 (m。場の燃える地面。0 で残さない)",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, chasePoolSeconds, 2.5f, "…残した火が燃え続ける秒", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, reverseDistance, 24.0f,
          "逆吸い：頭が止まる所の、プレイヤーからの距離 (m。何もしなければ、吸い終わる頃に口まで引かれて噛まれる距離)",
          HIKARI::Range(5.0f, 120.0f))
    FIELD(float, reverseHeight, 6.0f, "…頭が止まる所の、地面からの高さ (m)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, reverseMoveSpeed, 30.0f, "…止まる所へ寄る速さ (m/秒)", HIKARI::Range(1.0f, 50.0f))
    FIELD(float, reverseMoveSeconds, 3.5f, "…寄る秒の上限", HIKARI::Range(0.5f, 15.0f))
    FIELD(float, reverseOpenSeconds, 0.8f, "…予備：首を引いて口を開ける秒", HIKARI::Range(0.05f, 5.0f))
    FIELD(float, reverseRearMeters, 3.0f, "…首を引く長さ (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, reverseSeconds, 3.5f, "…吸い込む秒（途中で打ち切らない）", HIKARI::Range(0.3f, 15.0f))
    FIELD(float, reverseRange, 45.0f, "…吸い込みが届く長さ（口から。m）", HIKARI::Range(5.0f, 150.0f))
    FIELD(float, reverseHalfAngle, 35.0f, "…吸い込みが届く幅（口の向きからの角。度）", HIKARI::Range(1.0f, 90.0f))
    FIELD(float, reversePull, 3.2f, "…プレイヤーを引き寄せる速さ（届く端で。口に近いほど強い。m/秒）",
          HIKARI::Range(0.0f, 20.0f), HIKARI::Tip("歩き 4.0・走り 6.2 m/秒。走れば範囲から出られる強さにする。"))
    FIELD(float, reversePullNearScale, 1.8f, "…口のそばで引く強さ（倍率）", HIKARI::Range(1.0f, 5.0f))
    FIELD(float, reverseDrainPerSecond, 8.0f, "…範囲の中にいる間、ひょうたんから奪う霧の量（1 秒に）", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, reverseTurnDegrees, 35.0f, "…吸っている間に口をプレイヤーへ向け直す速さ（度/秒）", HIKARI::Range(0.0f, 360.0f))
    FIELD(float, reverseBiteMeters, 7.0f, "…口からこの距離まで引かれたら噛まれる (m)", HIKARI::Range(0.5f, 30.0f))
    FIELD(float, reverseBiteDamage, 28.0f, "…噛まれた時の威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, reverseBiteKnockback, 8.0f, "…噛まれた時に吹き飛ばす距離 (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, reverseMouthDamageScale, 2.0f, "…吸っている間に頭（口）へ当てた威力の倍率", HIKARI::Range(1.0f, 10.0f))
    FIELD(int, reversePostureHits, 2, "…吸っている間に頭へ当てた 1 発で、崩れの数えに足す回数（ふだんの 1 に足す）",
          HIKARI::Range(0, 10), HIKARI::Tip("崩れは技が終わってから、その場で入ります。"))
    FIELD(float, reverseRecoverSeconds, 0.9f, "…吸い終えて首を戻す秒", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, reversePuffSeconds, 0.0f,
          "…見た目：口へ引かれる煙の玉（流体）を出す間の秒（0 で出さない。玉は 4 つまでしか出せず、空に浮いた黒い塊に"
          "見えるので、ふだんは出さない：口へ流れ込む土ぼこりと火の粉は、見た目の側のエフェクトが出す）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, comboShare, 0.5f, "連携：突きの後に、もう一方の突き（噛みつき⇔突進）を間を空けずに続ける割合（後半）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, comboGapSeconds, 0.3f, "…続ける技までの秒", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, feelHeadHitTrauma, 0.25f, "島の上の戦いの手応え：頭に命中した時の揺れの強さ（0〜1。揺れは強さの 2 乗）",
          HIKARI::Range(0.0f, 1.0f), HIKARI::Group("島の上の戦いの手応え"),
          HIKARI::Tip("揺れ幅・長さは見た目（SerpentLook）の feelShake・feelShakeFrames。ヒットストップは時間の倍率を "
                      "feelStopScale にする F 数。"))
    FIELD(float, feelStrongHitTrauma, 0.9f,
          "…強い弾（目覚めた砲撃）が頭に命中した時の揺れの強さ（0〜1。隙の外でも頭がのけぞる）", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, feelStrongHitStopFrames, 14, "…その時のヒットストップ (F。0 で止めない)", HIKARI::Range(0, 60))
    FIELD(int, feelStrongSlowFrames, 18,
          "…止めが明けてから、ゆっくり動く長さ (F。頭への命中で。胴は、その 6 割。0 で出さない)", HIKARI::Range(0, 120))
    FIELD(float, feelStrongSlowScale, 0.35f, "…そのゆっくりの、時間の速さの倍率", HIKARI::Range(0.05f, 1.0f))
    FIELD(float, feelStrongRecoilScale, 2.1f, "…その時の、頭ののけぞりと体を走る波の倍率（ふだんの頭への命中が 1）",
          HIKARI::Range(0.1f, 4.0f))
    FIELD(float, feelStrongBodyTrauma, 0.72f,
          "…強い弾が胴に命中した時の揺れの強さ（胴でも、頭がのけぞり、体を波が走る）", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, feelStrongBodyStopFrames, 10, "…その時のヒットストップ (F)", HIKARI::Range(0, 60))
    FIELD(float, feelStrongBodyRecoilScale, 1.1f, "…その時の、頭ののけぞりと体を走る波の倍率", HIKARI::Range(0.1f, 4.0f))
    FIELD(float, feelFlinchSeconds, 0.65f, "…強い弾を受けた後、大蛇の動きが遅くなる秒（ひるみ。0 で遅くしない）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, feelFlinchSlow, 0.2f, "…ひるみの始めの、動きの速さの倍率（だんだん元へ戻る）", HIKARI::Range(0.05f, 1.0f))
    FIELD(float, feelFlareSeconds, 0.8f, "…強い弾を受けた後、体の火と中の稲光が燃え上がっている秒",
          HIKARI::Range(0.05f, 5.0f))
    FIELD(float, feelFireHitScale, 1.35f,
          "…火を吸った弾が当たった時に、上の手応え（揺れ・止め・のけぞり）へ掛ける倍率", HIKARI::Range(1.0f, 3.0f))
    FIELD(float, feelBittenTrauma, 0.85f, "…噛みつきが当たった時の揺れの強さ", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, feelBittenStopFrames, 14, "…噛みつきが当たった時のヒットストップ (F)", HIKARI::Range(0, 60))
    FIELD(int, feelDashStopFrames, 11, "…突進にはねられた時のヒットストップ (F)", HIKARI::Range(0, 60))
    FIELD(int, feelBoltStopFrames, 8, "…雷に打たれた時のヒットストップ (F)", HIKARI::Range(0, 60))
    FIELD(int, feelBombStopFrames, 6, "…煙火弾を受けた時のヒットストップ (F)", HIKARI::Range(0, 60))
    FIELD(float, feelBiteImpactTrauma, 0.95f, "…噛みつきが地面に刺さった時の揺れの強さ（すぐそばで）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, feelBiteImpactMeters, 45.0f, "…これより遠くで刺さった時は揺らさない (m)", HIKARI::Range(1.0f, 200.0f))
    FIELD(float, feelDownTrauma, 0.7f, "…崩れて頭が地面に落ちた時の揺れの強さ（すぐそばで）", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, feelDownStopFrames, 10, "…崩れて落ちた時のヒットストップ (F)", HIKARI::Range(0, 60))
    FIELD(float, feelDownMeters, 60.0f, "…これより遠くで崩れた時は揺らさない (m)", HIKARI::Range(1.0f, 300.0f))
    FIELD(float, feelStopScale, 0.05f, "…ヒットストップの間の時間の倍率", HIKARI::Range(0.0f, 1.0f))
    FIELD(bool, drawBetweenTicks, true,
          "見た目は、規則の前の tick と今の tick の間を、描画のフレームの時刻で補って描く",
          HIKARI::Group("見た目の描き方"),
          HIKARI::Tip("規則は 1 秒 60 回で進み、描画のフレームはそれと数が合いません（1 フレームに 1 tick 進む時と 2 tick "
                      "進む時が混ざる）。補わないと、速く動く大蛇の頭と体の煙が、なめらかに動くカメラに対してフレームごとに"
                      "前後へ跳ね、煙が震えてちらついて見えます（無頭の確かめは 1 フレームが 1 tick なので出ません）。"))
    FIELD(float, drawJumpMeters, 15.0f, "…1 tick で頭がこれより大きく動いた時（置き直し）は補わない (m)",
          HIKARI::Range(1.0f, 200.0f))
    FIELD(std::string, testAttack, {},
          "確かめ用：攻撃をこれだけにする（Curtain・Bars・Sweep・Cross・Aimed・Mist。空なら選ぶ）",
          HIKARI::Group("確かめ用"))
    FIELD(std::string, testGroundAttack, {},
          "確かめ用：島の上の戦いの技をこれだけにする（Bolts・Mists・Bite・Breath・Dash・ChaseBolts・Reverse・"
          "DelayedBite・ThunderBite。空なら選ぶ）")
    FIELD(bool, testCoiled, false, "確かめ用：島の上の戦いを、巻き付いた後（後半）から始める")
    FIELD(float, testFleeSpeed, 0.0f, "確かめ用：逃げる速さの上限を、追い始めからこの値にする (m/秒。0 は使わない)",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(int, traceEveryFrames, 0, "確かめ用：この F ごとに状態を記録へ書く（0 は書かない）", HIKARI::Range(0, 600))
    FIELD(float, testArenaHitSeconds, 0.0f, "確かめ用：島の上の戦いの間、この秒ごとに頭へ当てる（0 は使わない）",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, testArenaHitDamage, 150.0f, "確かめ用：…当てる威力", HIKARI::Range(0.0f, 100000.0f))
    NOTE(
        "演出の拍 Final.Erupt で崖の下から現れて決まった道筋をたどり、Final.Roar で吠え、Final.Fight から島の上の"
        "戦いになります（島の外周を回り、頭と胴に弾が当たる。外周を回る間に落雷・煙弾・噛みつき・ブレス・突進を出す。"
        "頭に決めた回数当てると、いまの技の後で崩れる）。HP が coilAtHealth を切ると島に巻き付き、輪の内が場になる"
        "（後半。追う雷・逆吸い・遅らせた噛みつき・雷の噛みつき・連携が加わる）。HP が"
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
    SerpentNeckRuntime neck;
    SerpentChaseRuntime chase;
    SerpentAttackRuntime attack;
    SerpentAbsorbRuntime absorb;
    SerpentArenaRuntime arena;
    SerpentSwayRuntime sway;
    SerpentGroundRuntime ground;
    // 見た目の補い：今の tick を進める前の状態（前の tick の終わり）。見た目が、これと今の状態の間を補って描く。
    SerpentState drawnFrom{};
    bool drawnFromValid = false;
    // 確かめ用の記録の数え。
    uint64_t tick = 0;
};

} // namespace Project_TD2_2
