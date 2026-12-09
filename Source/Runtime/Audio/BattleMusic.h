#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 戦場の背景音。場面の始めから空島の曲を流し、戦いが始まったらゲーム全体の値（Params）の Fight.State（戦いの段階）と
// Fight.Stage（ボスの段）を読んで段の曲へ替える。段が変わってその段の演出（登場・変わり目・第 3 段階の入り）が始まると、
// 前の曲をゆっくり消して無音で待ち、演出の資産のイベント区間「Music」に来た所から次の曲を上げる。演出が無い・飛ばした
// 時は、前の曲と次の曲を重ねて入れ替える。勝ち・負けで消す。戦いの流れ（Flow）やボスには触らない。
// 戦場の場面に 1 つ置く（どの物体に付けてもよい）。
struct BattleMusic : HIKARI::Component {
    HIKARI_COMPONENT(BattleMusic, "戦いの曲")
    NOTE("場面の始めに空島の曲が上がり、戦いが始まるまで流れます。段の演出（登場・変わり目・第 3 段階の入り）が始まると"
         "前の曲が消えていき、無音のまま、演出の資産のイベント区間「Music」に来た所から次の曲が上がります（登場：刀へ手を"
         "伸ばす所、変わり目：太陽を握りつぶす少し前、第 3 段階の入り：黒い煙が噴き上がる所）。上がり始める時刻は、演出の"
         "作業場で「Music」の区間を動かして変えます（聞かせたい所より少し前に置く）。演出が無い・飛ばした時は、演出が"
         "終わった所で前の曲と重ねて入れ替わります。曲は繰り返します。空の段は、前の曲を流し続けます。段の曲は場面の"
         "始めに読み込んでおきます（流す時に画が止まらないように）。音量は設定画面の音量（全体）が効きます。")
    FIELD(HIKARI::Sound, islandMusic, {}, "空島の曲（場面の始めから、戦いの最初の演出まで。空なら流さない）",
          HIKARI::Group("曲"))
    FIELD(HIKARI::Sound, stageOneMusic, {}, "第一形態の曲（空なら空島の曲のまま）")
    FIELD(HIKARI::Sound, stageTwoMusic, {}, "第二形態の曲（空なら第一形態の曲のまま）")
    FIELD(HIKARI::Sound, stageThreeMusic, {}, "第三形態（大蛇）の曲（空なら前の曲のまま）")
    FIELD(float, islandFadeSeconds, 3.0f, "場面の始めに、空島の曲が上がりきるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.1f), HIKARI::Group("移り方"))
    FIELD(float, musicOutSeconds, 3.8f,
          "段の演出が始まってから、前の曲が消えきるまで (秒。変わり目では、ボスが太陽へ手を伸ばす所（演出の 4.3 秒）"
          "より前に消えきる長さにする)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, musicInSeconds, 2.0f, "演出の「Music」から、次の曲が上がりきるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.1f))
    FIELD(float, crossFadeSeconds, 3.0f, "演出が無い・飛ばした時に、前の曲と次の曲が入れ替わる長さ (秒)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, winFadeSeconds, 3.0f, "勝った時、曲が消えるまで (秒)", HIKARI::Range(0.0f, 20.0f), HIKARI::Step(0.1f))
    FIELD(float, loseFadeSeconds, 2.0f, "負けた時、曲が消えるまで (秒)", HIKARI::Range(0.0f, 20.0f), HIKARI::Step(0.1f))
    FIELD(float, leaveFadeSeconds, 0.5f, "場面を離れた時（やり直し・ほかの場面へ）、曲が消えるまで (秒)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))

    void OnStart() override;
    void Update(float dt) override;
    void OnDestroy() override;

    // 動いている間の状態（保存しない）。
    bool islandPlaying = false; // 空島の曲が鳴っている
    int playingStage = 0;       // いま曲が鳴っている段（0 は段の曲が鳴っていない）
    int pendingStage = 0;       // 曲を入れ替える合図を待っている段（0 は待っていない）
    float waitSeconds = 0.0f;   // 待ち始めてからの実時間 (秒)
    bool sawCinematic = false;  // 待っている間に演出が始まった
    bool fadedOut = false;      // 待っている間に、演出が始まったので前の曲を消した（消えている最中も含む）
    bool cueRequested = false;  // 演出の「Music」が来た
    // 場面の始めに残っていた Fight.State（前の場面の値。-1 は無し）と、この場面の流れが値を出したか。出すまでは、前の
    // 場面の勝ち負け・戦いの値を読まない。
    int staleState = -1;
    bool fightSeen = false;
    float busySeconds = 0.0f;   // 最後に頼んだ入れ替わり・消える・上がるが終わるまでの実時間 (秒)
    bool ended = false;         // 勝ち・負けで曲を消した（この場面ではもう流さない）
};

// 演出（登場・変わり目・第 3 段階の入り）が、演出の資産のイベント区間「Music」に来た時に呼ぶ。待っている段の曲を上げる。
void CueBattleMusic();

} // namespace Project_TD2_2
