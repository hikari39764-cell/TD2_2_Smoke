#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// ボス戦の背景音。ゲーム全体の値（Params）の Fight.State（戦いの段階）と Fight.Stage（ボスの段）を読み、戦いが
// 始まったら段の曲を流し、段が変わったら次の曲へ移り、勝ち・負けで消す。戦いの流れ（Flow）やボスには触らない。
// 戦場の場面に 1 つ置く（どの物体に付けてもよい）。
struct BattleMusic : HIKARI::Component {
    HIKARI_COMPONENT(BattleMusic, "戦いの曲")
    NOTE("戦いが始まる（プレイヤーがボスへ近づく）と第一形態の曲が流れ、ボスの HP の 1 本目が空になると第二形態、"
         "2 本目が空になる（第 3 段階の大蛇へ移る）と第三形態の曲へ移ります。曲は繰り返します。"
         "空の段は、前の曲を流し続けます。音量は設定画面の音量（全体）が効きます。")
    FIELD(HIKARI::Sound, stageOneMusic, {}, "第一形態の曲（空なら流さない）", HIKARI::Group("曲"))
    FIELD(HIKARI::Sound, stageTwoMusic, {}, "第二形態の曲（空なら第一形態の曲のまま）")
    FIELD(HIKARI::Sound, stageThreeMusic, {}, "第三形態（大蛇）の曲（空なら前の曲のまま）")
    FIELD(float, startFadeSeconds, 1.0f, "戦いが始まった時、曲が上がるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.1f), HIKARI::Group("移り方"))
    FIELD(float, changeFadeSeconds, 2.0f, "段が変わった時、前の曲が消えて次の曲が上がるまで (秒)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, winFadeSeconds, 3.0f, "勝った時、曲が消えるまで (秒)", HIKARI::Range(0.0f, 20.0f), HIKARI::Step(0.1f))
    FIELD(float, loseFadeSeconds, 2.0f, "負けた時、曲が消えるまで (秒)", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Step(0.1f))
    FIELD(float, leaveFadeSeconds, 0.5f, "戦いの途中で場面を離れた時（やり直し・ほかの場面へ）、曲が消えるまで (秒)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))

    void OnStart() override;
    void Update(float dt) override;
    void OnDestroy() override;

    // 動いている間の状態（保存しない）。
    int playingStage = 0; // いま曲を流している段（0 はまだ流していない）
    bool ended = false;   // 勝ち・負けで曲を消した（この場面ではもう流さない）
};

} // namespace Project_TD2_2
