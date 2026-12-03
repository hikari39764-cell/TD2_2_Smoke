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
    FIELD(float, serpentLength, 62.0f, "体の長さの上限（追跡戦。m。超えた尾は消える）", HIKARI::Range(5.0f, 400.0f))
    FIELD(float, spineSpacing, 1.5f, "背骨の点の間の下限 (m。体が長い時は、長さ ÷ 点の数まで広げる)",
          HIKARI::Range(0.3f, 10.0f))
    FIELD(float, showLength, 240.0f, "演出（決まった道筋）の間の体の長さの上限 (m)", HIKARI::Range(5.0f, 400.0f))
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
    FIELD(float, chaseRadiusMin, 150.0f, "輪の水平の半径の下限 (m)", HIKARI::Range(20.0f, 2000.0f))
    FIELD(float, chaseRadiusMax, 330.0f, "輪の水平の半径の上限 (m)", HIKARI::Range(20.0f, 2000.0f))
    FIELD(float, chaseHeightMin, 3330.0f, "輪の高さの下限（世界の Y）", HIKARI::Range(-10000.0f, 10000.0f))
    FIELD(float, chaseHeightMax, 3520.0f, "輪の高さの上限（世界の Y）", HIKARI::Range(-10000.0f, 10000.0f))
    FIELD(float, chaseWeaveMeters, 12.0f, "蛇行の振れ幅 (m。輪の外と内へ)", HIKARI::Range(0.0f, 80.0f))
    FIELD(float, chaseWeaveWavelength, 180.0f, "蛇行の 1 周期の長さ (m)", HIKARI::Range(20.0f, 2000.0f))
    FIELD(int, chaseLoopSeed, 7, "輪の起伏の形の種（同じ種なら同じ輪）", HIKARI::Range(0, 100000))
    FIELD(float, chaseLookAheadMeters, 60.0f, "頭が狙う、輪の上の先の点までの長さ (m)", HIKARI::Range(5.0f, 400.0f))
    FIELD(float, chaseTurnDegreesPerSecond, 60.0f, "頭が向きを変えられる速さ（度/秒）", HIKARI::Range(5.0f, 360.0f))

    FIELD(float, chaseLeadDistance, 90.0f, "プレイヤーの前に保つ距離 (m)", HIKARI::Range(5.0f, 400.0f),
          HIKARI::Group("追跡戦の速さ"))
    FIELD(float, chaseSpeedGain, 0.6f, "距離のずれを速さへ足す強さ（1/秒。速さ＝プレイヤーの速さ＋強さ×ずれ）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, chaseMinSpeed, 14.0f, "速さの下限 (m/秒)", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, chaseMaxSpeed, 40.0f, "速さの上限 (m/秒)", HIKARI::Range(1.0f, 200.0f))
    FIELD(float, chaseSpeedChangePerSecond, 20.0f, "速さを変えられる強さ (m/秒²。演出の速さから下げる時も)",
          HIKARI::Range(1.0f, 500.0f))
    FIELD(float, chaseSurgeDistance, 25.0f, "この距離まで近づかれたら、急に速くして振り切る (m)",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(float, chaseSurgeSpeed, 55.0f, "…振り切る速さ (m/秒)", HIKARI::Range(1.0f, 300.0f))
    FIELD(float, chaseSurgeSeconds, 1.5f, "…振り切る長さ (秒)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, chaseWaitDistance, 180.0f, "これより離れたら、下限の速さまで落として待つ (m)",
          HIKARI::Range(10.0f, 2000.0f))
    FIELD(float, chaseReturnDistance, 260.0f,
          "これより離れたら、輪を外れてプレイヤーの前の輪の点へ戻る (m。待つ距離まで近づいたら輪へ戻る)",
          HIKARI::Range(10.0f, 5000.0f))
    FIELD(float, chaseReturnSpeed, 100.0f,
          "…戻る間の速さの上限 (m/秒。演出の終わりに遠くにいる時も、まずこれで戻る。待つ距離に着くまでに下限の速さへ"
          "落とし切れるよう、近づくと自分で落とす)",
          HIKARI::Range(1.0f, 300.0f))

    FIELD(float, chaseSmokePerSecond, 2.0f, "筋斗雲：乗っている間、毎秒使う霧の量", HIKARI::Range(0.0f, 50.0f),
          HIKARI::Group("追跡戦の霧"))
    FIELD(float, chaseBoostSmokePerSecond, 3.0f, "…加速している間、さらに毎秒使う量", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, chaseEmptyGraceSeconds, 2.5f, "霧が尽きてから雲を降ろすまでの猶予（秒。この間に吸えば戻る）",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, chaseEmptySpeedScale, 0.45f, "…猶予の間の雲の速さの倍率", HIKARI::Range(0.05f, 1.0f))
    FIELD(float, chaseEmptySinkSpeed, 4.0f, "…猶予の間に沈む速さ (m/秒)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, chaseMinSmokeToSummon, 10.0f, "霧がこれより少ないと、雲を呼べず、落ちても受け止めない",
          HIKARI::Range(0.0f, 100.0f))

    FIELD(float, chaseFirstAttackSeconds, 4.0f, "追跡戦に入ってから最初の攻撃までの秒", HIKARI::Range(0.0f, 60.0f),
          HIKARI::Group("攻撃の間合い"))
    FIELD(float, attackIntervalMin, 4.0f, "攻撃の間の秒の下限", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, attackIntervalMax, 6.5f, "攻撃の間の秒の上限", HIKARI::Range(0.5f, 60.0f))
    FIELD(int, attackSeed, 20261204, "攻撃の選び方の種（同じ種なら同じ並び）", HIKARI::Range(0, 2147483647))
    FIELD(float, attackBoltWeight, 0.5f, "雷を選ぶ割合（残りは霧）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, attackAlternateChance, 0.7f, "前と違う攻撃を選ぶ割合（雷と霧を交互にする強さ）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, attackMistGuaranteeFraction, 0.3f, "霧の量がこの割合（容量に対して）より少ないと、次は必ず霧",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, attackMaxDistance, 220.0f, "プレイヤーがこれより離れている間は攻撃しない (m)",
          HIKARI::Range(10.0f, 5000.0f))

    FIELD(float, boltChargeSeconds, 1.0f, "雷：予兆の秒（この後に落ちる）", HIKARI::Range(0.1f, 5.0f),
          HIKARI::Group("雷"))
    FIELD(float, boltLeadSeconds, 1.0f, "雷：落ちる所＝プレイヤーの今の所＋速度×この秒", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, boltStrikeSeconds, 0.1f, "雷：落ちた光の秒（当たりは落ちた tick に 1 度だけ）",
          HIKARI::Range(0.02f, 1.0f))
    FIELD(float, boltFadeSeconds, 0.5f, "雷：残る光の秒", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, boltRadius, 4.0f, "雷：当たる半径（落ちる所から。m）", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, boltDamage, 28.0f, "雷：威力", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, boltTripleChance, 0.35f, "雷：三連にする割合", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, boltTripleGapSeconds, 0.3f, "雷：三連の間の秒（落ちる所も、その秒の分だけ先へずれる）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, boltChargeFallSeconds, 0.3f, "雷：落ちた後、溜めの光（charge）が 0 へ戻る秒",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, boltHitSlowSeconds, 0.6f, "雷：当たった後、雲が遅くなる秒（雲からは落ちない）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, boltHitSpeedScale, 0.5f, "…その間の雲の速さの倍率", HIKARI::Range(0.05f, 1.0f))

    FIELD(int, mistCountMin, 1, "霧：一度に吐く数の下限", HIKARI::Range(1, 4), HIKARI::Group("霧の塊"))
    FIELD(int, mistCountMax, 3, "霧：一度に吐く数の上限", HIKARI::Range(1, 4))
    FIELD(float, mistRadius, 2.2f, "霧：塊の半径 (m)", HIKARI::Range(0.3f, 10.0f))
    FIELD(float, mistMeetSeconds, 3.0f, "霧：まっすぐ飛ぶプレイヤーと出会うまでの秒（速さはこれで決まる）",
          HIKARI::Range(0.5f, 10.0f))
    FIELD(float, mistMeetStepSeconds, 0.4f, "霧：2 つ目からの塊は、この秒ずつ後で出会う", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, mistSpreadMeters, 4.0f, "霧：塊どうしの横の間 (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, mistMinSpawnDistance, 18.0f,
          "霧：吐く所とプレイヤーの最小の距離 (m)。体がこれより近い時は、頭の方へずらした所から吐く",
          HIKARI::Range(0.0f, 80.0f))
    FIELD(float, mistHomingDegreesPerSecond, 40.0f,
          "霧：プレイヤー（の先回りの所）へ向きを寄せる速さ（度/秒。0 はまっすぐ。速さは変えない）",
          HIKARI::Range(0.0f, 360.0f))
    FIELD(float, mistLifeSeconds, 7.0f, "霧：漂う秒（過ぎたら薄れて消える）", HIKARI::Range(1.0f, 30.0f))
    FIELD(float, mistPullSeconds, 0.35f, "霧：吸い込みに捕まってから入りきるまでの秒", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, mistSmoke, 20.0f, "霧：吸った時に増える霧の量", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, mistDamage, 8.0f, "霧：吸わずに当たった時の威力（雲からは落ちない）", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, mistCatchRange, 10.0f, "霧：ひょうたんの口から捕まえられる距離 (m)", HIKARI::Range(1.0f, 40.0f))
    FIELD(float, mistCatchFanDegrees, 70.0f,
          "霧：捕まえられる扇の片側の角度（度。ひょうたんの向きから左右へ。高さの差は問わない）",
          HIKARI::Range(5.0f, 90.0f))
    FIELD(float, mistCatchOverheadMeters, 2.5f,
          "霧：真上・真下の扱いにする水平の距離 (m)。この内側の塊は、向きに関係なく捕まえられる",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, mistPlayerRadius, 1.0f, "霧：プレイヤーに当たる半径（塊の半径に足す。m）", HIKARI::Range(0.1f, 5.0f))
    FIELD(float, mistBurstSeconds, 0.35f, "霧：弾けた塊を残す秒", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, mistFadeSeconds, 0.6f, "霧：薄れて消える秒", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, mistHitSlowSeconds, 0.3f, "霧：当たった後、雲が遅くなる秒", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, mistHitSpeedScale, 0.7f, "…その間の雲の速さの倍率", HIKARI::Range(0.05f, 1.0f))

    FIELD(std::string, testAttack, {}, "確かめ用：攻撃をこれだけにする（Bolt・Bolt3・Mist。空なら選ぶ）",
          HIKARI::Group("確かめ用"))
    FIELD(int, traceEveryFrames, 0, "確かめ用：この F ごとに状態を記録へ書く（0 は書かない）", HIKARI::Range(0, 600))
    NOTE("演出の拍 Final.Erupt で崖の下から現れて決まった道筋をたどり、Final.Roar で吠え、Final.Settle から追跡戦の"
         "動き（島の周りの輪・プレイヤーの前を保つ速さ・雷と霧の攻撃・筋斗雲の霧の消費）に切り替わります。"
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
    SerpentSmokeRuntime smoke;
    // 確かめ用の記録の数え。
    uint64_t tick = 0;
};

} // namespace Project_TD2_2
