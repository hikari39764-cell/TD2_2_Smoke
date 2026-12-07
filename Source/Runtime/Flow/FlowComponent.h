#pragma once

#include <cstdint>
#include <string>

#include "HIKARI/Game.h"
#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2 {

// ゲーム全体の値（Params）の ID。ProjectSettings/runtime_bindings.json の宣言と同じ名前・型（Int）にする。値は
// FlowPhase の番号。
inline constexpr std::string_view kFightStateVariable = "Fight.State";
// 戦いの段（Int。1・2：ボスの HP の条の何本目、3：第 3 段階＝大蛇の追跡戦）。ボスの段の番号をそのまま出す。
inline constexpr std::string_view kFightStageVariable = "Fight.Stage";

// 1 戦の流れの段階。値は Fight.State の値と同じ。
enum class FlowPhase { Waiting, Fighting, Lost, Won };

// 戦いの流れ（開始・負け・勝ち・やり直し）と、戦いの HUD の設定。1 シーンに 1 つ置く。
struct Flow : HIKARI::Component {
    HIKARI_COMPONENT(Flow, "戦いの流れと HUD")
    // 流れ
    FIELD(float, engageDistance, 18.0f, "戦いが始まる、プレイヤーとボスの水平の距離 (m)", HIKARI::Range(0.0f, 500.0f),
          HIKARI::Group("戦いの流れ"))
    FIELD(float, fallDepth, 20.0f, "戦いが始まる前のプレイヤーの高さから、これだけ落ちたら負け (m)",
          HIKARI::Range(1.0f, 10000.0f))
    FIELD(float, loseFadeSeconds, 2.0f, "負け：画面が暗くなりきるまで (秒)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, loseRestartSeconds, 3.0f, "負け：やり直すまで (秒。負けてから)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, winFadeSeconds, 2.0f, "勝ち：画面が明るくなりきるまで (秒)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, winRestartSeconds, 3.0f, "勝ち：やり直すまで (秒。勝ってから)", HIKARI::Range(0.0f, 60.0f))
    // 負け・勝ちの画面の色（暗い赤・白）と、色が最も濃くなった時の不透明度。
    FIELD(HIKARI::Color3, loseColor, (HIKARI::Color3{0.3f, 0.0f, 0.0f}), "負けの画面の色")
    FIELD(float, loseOpacity, 0.9f, "負けの色が最も濃くなった時の不透明度", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(HIKARI::Color3, winColor, (HIKARI::Color3{1.0f, 1.0f, 1.0f}), "勝ちの画面の色")
    FIELD(float, winOpacity, 0.9f, "勝ちの色が最も濃くなった時の不透明度", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))
    NOTE("やり直しは、いまのシーンを読み直します。戦いは、プレイヤーがボスへ近づく（または最初にボスへ当てる）"
         "まで始まらず、それまでボスは動きません。")
    // HUD の置き場所と大きさ。参照の画面（1920 × 1080）の点。HP・煙・スタミナは左上、回復の残りは左下。
    FIELD(float, playerBarX, 60.0f, "プレイヤーの条の左端 X", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f),
          HIKARI::Group("戦いの HUD"))
    FIELD(float, playerBarTop, 50.0f, "プレイヤーの条の一番上（HP）の Y", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, playerBarWidth, 420.0f, "プレイヤーの条の長さ", HIKARI::Range(10.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, healthBarHeight, 24.0f, "HP の条の太さ", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, staminaBarHeight, 16.0f, "スタミナの条の太さ", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, smokeBarHeight, 16.0f, "煙の量の条の太さ", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, healSquareSize, 20.0f, "回復の残り回数の印の一辺", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, barGap, 10.0f, "条と条の間", HIKARI::Range(0.0f, 100.0f), HIKARI::Step(1.0f))
    FIELD(float, healSquareX, 60.0f, "回復の印の左端 X（画面の左下）", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, healSquareBottom, 1020.0f, "回復の印の下端 Y", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    // 火弾の残り時間の細い条（煙の条のすぐ下。火弾の間だけ出す）の太さと、煙の条との間。
    FIELD(float, fireShotBarHeight, 5.0f, "火弾の残り時間の条の太さ（煙の条のすぐ下）", HIKARI::Range(1.0f, 100.0f),
          HIKARI::Step(1.0f))
    FIELD(float, fireShotBarGap, 3.0f, "…煙の条との間", HIKARI::Range(0.0f, 100.0f), HIKARI::Step(1.0f))
    // 煙の条の目盛り：1 発ぶんの煙（ヒョウタン砲撃の smokeCost）ごとに細い線を引く。あと何発撃てるか、吸える空きが
    // あるかを、条の長さだけで読めるようにする。1 発ぶんが細かすぎる時（条が 12 より多く割れる時）は引かない。
    FIELD(bool, smokeBarTicks, true, "煙の量の条に、1 発ぶんごとの目盛りを出す")
    FIELD(float, smokeBarTickWidth, 3.0f, "…目盛りの線の太さ", HIKARI::Range(0.5f, 20.0f), HIKARI::Step(0.5f))
    FIELD(HIKARI::Color3, smokeBarTickColor, (HIKARI::Color3{0.03f, 0.03f, 0.04f}), "…目盛りの線の色")
    FIELD(float, smokeBarTickOpacity, 0.85f, "…目盛りの線の不透明度", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.01f))
    // 押したのに撃てなかった時（空撃ち）：足りない方の条（煙か、スタミナ）の底が、この色で光って元へ戻る。
    FIELD(HIKARI::Color3, dryFireFlashColor, (HIKARI::Color3{0.95f, 0.18f, 0.12f}),
          "撃てなかった時に、足りない方の条の底が光る色")
    FIELD(float, dryFireFlashSeconds, 0.35f, "…光ってから元の色へ戻るまで (秒、0 は光らない)",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f))
    // ボスの HP の帯は画面の下の中央。名前は帯の上に、帯の左端にそろえて出す。
    FIELD(float, bossBarWidth, 960.0f, "ボスの HP の条の長さ（画面の下の中央）", HIKARI::Range(10.0f, 1920.0f),
          HIKARI::Step(1.0f))
    FIELD(float, bossBarHeight, 22.0f, "ボスの HP の条の太さ", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, bossBarTop, 960.0f, "ボスの HP の条の上端 Y", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(std::string, bossName, "灰燼の処刑人、アスケラッド",
          "ボスの名前（字を足したら Tools/SpriteFont/HudFont.chars.txt から字の絵を作り直す）")
    FIELD(float, bossNameSize, 32.0f, "…字の大きさ（0 で出さない）", HIKARI::Range(0.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, bossNameGap, 10.0f, "…条との間", HIKARI::Range(0.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(HIKARI::Color3, bossNameColor, (HIKARI::Color3{0.92f, 0.9f, 0.86f}), "…字の色")
    // 条の色。底は半透明の深い灰色。
    FIELD(HIKARI::Color3, backColor, (HIKARI::Color3{0.08f, 0.08f, 0.09f}), "条の底の色")
    FIELD(float, backOpacity, 0.6f, "条の底の不透明度", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.01f))
    FIELD(HIKARI::Color3, healthColor, (HIKARI::Color3{0.82f, 0.12f, 0.12f}), "HP の色")
    // プレイヤーが燃えている間（Player.Burn が 0 より大きい間）の HP の色。消えたら healthColor へ戻る。
    FIELD(HIKARI::Color3, burningHealthColor, (HIKARI::Color3{1.0f, 0.5f, 0.1f}), "燃えている間（炎上）の HP の色")
    FIELD(HIKARI::Color3, staminaColor, (HIKARI::Color3{0.25f, 0.75f, 0.28f}), "スタミナの色")
    FIELD(HIKARI::Color3, healColor, (HIKARI::Color3{0.85f, 0.85f, 0.55f}), "回復の残り回数の印の色")
    FIELD(HIKARI::Color3, smokeColor, (HIKARI::Color3{0.45f, 0.65f, 0.68f}), "煙の量の色")
    // 火弾の間（Gourd.FireShot が 0 より大きい間）の煙の条と、残り時間の条の色。切れたら smokeColor へ戻る。
    FIELD(HIKARI::Color3, fireSmokeColor, (HIKARI::Color3{1.0f, 0.45f, 0.1f}),
          "火弾の間の煙の量の色（残り時間の条も同じ色）")
    // 満杯で吸おうとした時（Gourd.Blocked が 0 より大きくなった時）に煙の条が光る色と、元の色へ戻るまでの秒。
    FIELD(HIKARI::Color3, smokeBlockedColor, (HIKARI::Color3{1.0f, 1.0f, 1.0f}),
          "満杯で吸おうとした時に煙の量の条が光る色")
    FIELD(float, smokeBlockedFlashSeconds, 0.3f, "…光ってから元の色へ戻るまで (秒、0 は光らない)",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.01f))
    // ボスの HP の条はフェーズごとに 1 本。フェーズ 1 は灰白。1 本目が空になると、同じ条が火の橙で
    // 左から bossRefillSeconds 秒かけて満ちて戻る（Boss.PhaseSeconds で測る。変わり目の演出では、構えの拍
    // （1.8 秒）の始めから満ち始める）。
    FIELD(HIKARI::Color3, bossPhaseOneColor, (HIKARI::Color3{0.78f, 0.77f, 0.74f}), "ボスの HP の色（フェーズ 1 の条）")
    FIELD(HIKARI::Color3, bossPhaseTwoColor, (HIKARI::Color3{1.0f, 0.42f, 0.08f}),
          "ボスの HP の色（フェーズ 2 の条。満ちて戻る時も同じ色）")
    FIELD(float, bossRefillSeconds, 1.5f, "ボスの条：1 本目が空になった後、2 本目が左から満ちきるまで (秒。0 で一度に)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))
    NOTE("値はゲーム全体の値（Params。Player.*・Gourd.*・Boss.*）から読みます。文字はボスの名前だけで、"
         "同じ物体の「スプライトフォント」で描きます（無ければ名前は出ません）。"
         "回復の印は、残っている回数だけ並びます。"
         "火弾の間（Gourd.FireShot が 0 より大きい間）は、煙の条の色が変わり、すぐ下に残り時間の条が"
         "出て減っていきます（残り ÷ ヒョウタンの火弾の長さ）。"
         "満杯で吸おうとした時（Gourd.Blocked が 0 より大きくなった時）は、煙の条が光る色から"
         "元の色へ戻ります（吸い込みを始め直すたびに 1 回）。"
         "ボスの HP の条はフェーズごとに 1 本で、同じ場所に出ます（Boss.Phase と Boss.PhaseSeconds を読む）。"
         "ボスの変わり目の長さはボスの phaseShiftFrames です（条が満ちきる長さはそれより短くしておく）。")

    // 実行時の状態は保存しない。
    FlowPhase phase = FlowPhase::Waiting;
    // いまの段階に入ってからの固定 tick 数。
    uint64_t phaseTicks = 0;
    // 戦いが始まったか（Fighting に入ったら立つ）。始まる前に負けた時は、ボスを止めたままにする（止めを外すと
    // 登場が始まってしまう）。
    bool engaged = false;
    uint64_t tick = 0;
    // 戦いの始まりのプレイヤーの高さ（落下の判定の基準）。
    bool startHeightKnown = false;
    float startHeight = 0.0f;
    bool restartRequested = false;
    bool restartRejectedLogged = false;
    // HUD の矩形を出せなかった警告を出したか（1 回だけ出す）。
    bool hudRejectedLogged = false;
    // Fight.Stage へ最後に出した段（0 はまだ出していない）。
    int publishedStage = 0;
    // 空撃ち（押したのに撃てなかった）を最後に見た数と、それからの秒、足りなかったのがスタミナか（偽なら煙）。
    bool dryFirePrimed = false;
    uint64_t seenDryFires = 0;
    float dryFireSeconds = 1000.0f;
    bool dryFireStamina = false;
};

} // namespace Project_TD2_2
