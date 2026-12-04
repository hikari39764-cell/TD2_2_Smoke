#pragma once

#include "HIKARI/Game.h"
#include "../Player/Player.h"

namespace Project_TD2_2 {

// チュートリアルの課題の流れ。歩く・見回す → ロックオン → ひょうたん（撃つ・吸う）→ 回避 → 回復 の順に、実際にやると
// 次へ進む。全部終わると壁（StageBarrier）を開ける。画面の文は同じ物体の TutorialHud が描く。
struct TutorialFlow : HIKARI::Component {
    HIKARI_COMPONENT(TutorialFlow, "チュートリアルの流れ")
    NOTE("課題は 歩く・見回す → ロックオン → ひょうたん → 回避 → 回復 の順で、実際にやると次へ進みます。全部終わると"
         "「終わると開く壁」の通れない壁を開けます。画面の文は同じ物体の「チュートリアルの画面」が描きます。")
    FIELD(HIKARI::Entity, gate, {}, "終わると開く壁（通れない壁の部品を持つ物体）", HIKARI::Group("つなぎ"))
    FIELD(HIKARI::Entity, target, {}, "練習の的（ロックオンと撃つ課題の相手）")
    FIELD(float, walkMeters, 8.0f, "歩く課題：歩く距離 (m)", HIKARI::Range(0.0f, 200.0f), HIKARI::Step(0.5f),
          HIKARI::Group("課題の量"))
    FIELD(float, lookDegrees, 180.0f, "見回す課題：カメラを回す角度の合計 (度)", HIKARI::Range(0.0f, 3600.0f),
          HIKARI::Step(5.0f))
    FIELD(int, shotHits, 3, "撃つ課題：的に当てる数", HIKARI::Range(0, 100))
    FIELD(float, absorbSeconds, 1.0f, "吸う課題：吸い込み続ける時間の合計 (秒)", HIKARI::Range(0.0f, 30.0f),
          HIKARI::Step(0.1f))
    FIELD(int, rollCount, 2, "回避の課題：回避する数", HIKARI::Range(0, 20))
    FIELD(float, healHealthShare, 0.6f, "回復の課題の始めに、HP をこの割合まで減らす（回復は HP が満タンだとできない）",
          HIKARI::Range(0.05f, 0.99f), HIKARI::Step(0.01f))
    FIELD(bool, restoreAfterHeal, true, "回復の課題の後で、HP と回復の回数を満たす（ボス戦へ持ち越さない）")
    FIELD(float, clearSeconds, 1.2f, "課題ができてから次の課題へ移るまで (秒。この間に文が薄れて消える)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f), HIKARI::Group("間"))
    FIELD(float, moveTeleportMeters, 3.0f, "1 tick でこれより大きく動いたら歩いた距離に数えない (m。置き直し除け)",
          HIKARI::Range(0.1f, 100.0f), HIKARI::Step(0.1f))

    // いまの課題（0 から。5 で全部終わり）。
    STATE(int, step, 0)
    // 課題の中の 2 つまでの目標の、いまの量（目標の量に届くとできた）。
    STATE(float, goalA, 0.0f)
    STATE(float, goalB, 0.0f)
    // いまの課題が始まってからの時間。
    STATE(float, stepTime, 0.0f)
    // できてからの時間（できていない間は負）。
    STATE(float, clearTime, -1.0f)
    // 全部終わってからの時間（終わっていない間は負）。
    STATE(float, doneTime, -1.0f)

    // 前の tick の様子（差を数える）。
    bool started = false;
    HIKARI::GameProjectFloat3 lastPosition{};
    HIKARI::GameProjectFloat3 lastForward{};
    PlayerState lastState = PlayerState::Normal;
    int seenHits = 0;
    bool healSeen = false;
};

} // namespace Project_TD2_2
