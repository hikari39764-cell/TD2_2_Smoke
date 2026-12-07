#pragma once

#include "HIKARI/Project/WorldView.h"
#include "../Boss/BossFrame.h"
#include "FinalEndingComponent.h"

namespace Project_TD2_2 {

// 第 3 段階の締めの演出の規則（固定 tick。ボスの tick の中、FinalPhaseRules::Step の後）：追跡戦で大蛇の頭に近づいた
// tick に、表を読み、舞台を決め、大蛇を演出の段へ切り替えて、演出の資産を流す。演技の間は、プレイヤーを止めて雲の
// 速度を表へ付いて行かせ、大蛇の頭を表で動かし、雷を出し、イベント区間 Ending.<拍> の規則を 1 度ずつ済ませる。
// 資産の終わりでカメラを渡す段へ、渡し終えたら済み。飛ばした時は、大蛇を消して撃破にする。表・資産・舞台の物体が
// 使えない時は始めず（警告を 1 度書く）、ふだんの勝ち方（頭に追い付く）に任せる。
class FinalEndingRules final {
public:
    static bool Enabled(const FinalEnding* ending) { return ending != nullptr && ending->endingEnabled; }
    // 固定 tick ごと。
    static void Step(BossFrame& frame, HIKARI::ObjectView bossObject);
    // 演技か渡しの間（HUD はプレイヤーの条を引っ込める）。
    static bool Cinematic(const FinalEnding* ending) {
        return ending != nullptr &&
               (ending->state.beat == FinalEndingBeat::Show || ending->state.beat == FinalEndingBeat::Settle);
    }
    // プレイヤーの入力を止めておく間（飛ばす入力を受ける間）。
    static bool HoldsPlayer(const FinalEnding* ending) {
        return ending != nullptr && ending->state.beat == FinalEndingBeat::Show;
    }
    static const char* BeatName(FinalEndingBeat beat);
};

} // namespace Project_TD2_2
