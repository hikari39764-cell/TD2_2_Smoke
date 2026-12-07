#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"
#include "OpeningComponent.h"

namespace Project_TD2_2 {

struct Player;

// 開幕の演出の規則（固定 tick。GameTick の後、GameLoop の前）：流すと決めた場面の最初の tick（プレイヤーが整った後）に、
// 表を読み、舞台を置き、演出の資産と霧の塊を流す。演技の間は、プレイヤーの入力を止め、イベント区間 Opening.<拍> の
// 規則を 1 度ずつ済ませる。資産の終わりでカメラを渡す段へ、渡し終えたら済み。飛ばした時は、すぐ済み（渡さない）。
// 表・資産・舞台の物体が使えない時は始めず（警告を 1 度書く）、演出の無い始まりにする。
class OpeningRules final {
public:
    // 固定 tick ごと（場面の Opening を全部進める）。
    static void Step(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
    // 開幕の演出がまだ終わっていない（流すと決めた後、始まる前・演技・渡しの間）。チュートリアルの課題と字は、この間
    // 出さない。
    static bool Blocking();
    // 演技か渡しの間。
    static bool Cinematic(const Opening& opening) {
        return opening.state.pending &&
               (opening.state.beat == OpeningBeat::Show || opening.state.beat == OpeningBeat::Settle);
    }
    // プレイヤーの入力を止めておく間（飛ばす入力を受ける間）。
    static bool HoldsPlayer(const Opening& opening) {
        return opening.state.pending && opening.state.beat == OpeningBeat::Show;
    }
    static const char* BeatName(OpeningBeat beat);
};

} // namespace Project_TD2_2
