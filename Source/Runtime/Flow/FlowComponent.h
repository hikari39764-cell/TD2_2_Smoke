#pragma once

#include <cstdint>

#include "HIKARI/Game.h"
#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2 {

// ゲーム全体の値（Params）の ID。ProjectSettings/runtime_bindings.json の宣言と同じ名前・型（Int）にする。値は
// FlowPhase の番号。
inline constexpr std::string_view kFightStateVariable = "Fight.State";
// 戦いの段（Int。1・2：ボスの HP の条の何本目、3：第 3 段階＝大蛇の追跡戦）。ボスの段の番号をそのまま出す。
inline constexpr std::string_view kFightStageVariable = "Fight.Stage";
// 戦いの時計の合計（秒。演出・ポーズの間は進まない）。
inline constexpr std::string_view kFightSecondsVariable = "Fight.Seconds";

// 1 戦の流れの段階。値は Fight.State の値と同じ。
enum class FlowPhase { Waiting, Fighting, Lost, Won };

// 戦いの流れ（開始・負け・勝ち・やり直し）。1 シーンに 1 つ置く（置かなければ既定値の流れで動く）。画面の HUD と
// 決着の画面は Hud/ の部品（PlayerHud・BossHud・FightEndScreen）が描く。
struct Flow : HIKARI::Component {
    HIKARI_COMPONENT(Flow, "戦いの流れ")
    // 流れ
    static constexpr float engageDistance = 18.0f; // 戦いが始まる、プレイヤーとボスの水平の距離 (m)
    static constexpr float fallDepth = 20.0f;      // 戦いが始まる前のプレイヤーの高さから、これだけ落ちたら負け (m)
    // 負け：やり直すまで (秒。負けてから。決着の画面はこの時刻に覆いへ沈みきる)
    static constexpr float loseRestartSeconds = 5.0f;
    // 勝ち：やり直すまで (秒。勝ってから。決着の画面はこの時刻に覆いへ沈みきる)
    static constexpr float winRestartSeconds = 6.0f;
    // やり直しは、いまのシーンを読み直します。戦いは、プレイヤーがボスへ近づく（または最初にボスへ当てる）
    // まで始まらず、それまでボスは動きません。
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
    // 負けた後にやり直しの選びで選ばれたやり直し方（RetryChoice の番号。0 はまだ）。
    int retryChoice = 0;
    bool restartRejectedLogged = false;
    // Fight.Stage へ最後に出した段（0 はまだ出していない）。
    int publishedStage = 0;
};

} // namespace Project_TD2_2
