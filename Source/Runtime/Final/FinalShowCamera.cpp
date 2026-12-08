#include "FinalShowCamera.h"

#include "../BossBody/BossCinematicShared.h"
#include "../Common/VectorMath.h"
#include "../Player/PlayerRules.h"

namespace Project_TD2_2 {

void FinalShowCamera::Submit(const Handoff& handoff, Player& player) {
    // 演技の間も、同じ頼みを重み 0 で出しておく（資産を止めた tick に初めて頼むと、1 フレームだけゲームのカメラの素の
    // 画が出る。変わり目の演出と同じ）。
    if ((!handoff.showing && !handoff.settling) || !handoff.filmValid)
        return;
    const float u =
        handoff.showing ? 0.0f : BossCinematicShared::SettleBySeconds(handoff.settleClock, handoff.settleSeconds);
    PlayerCinematicRequest request;
    request.eye = handoff.filmEye;
    request.target = handoff.filmTarget;
    request.fovRadians = handoff.filmFov;
    request.gameWeight = VectorMath::Smootherstep(u);
    request.focus = handoff.focus;
    PlayerRules::RequestCinematic(player, request);
}

void FinalShowCamera::Update(const FinalPhase& final, Player& player) {
    const FinalPhaseState& state = final.state;
    // 大蛇が島から空へ逃げる間（と、確かめ用に済みの後も）、ゲームのカメラを大蛇の頭へ向ける（姿勢はゲームのカメラの
    // まま。重み 1）。
    if ((state.beat == FinalBeat::Flee && final.finalFleeFaceSerpent) ||
        (state.beat == FinalBeat::Done && final.testFaceSerpent)) {
        PlayerCinematicRequest request;
        request.gameWeight = 1.0f;
        request.focus = state.focus;
        PlayerRules::RequestCinematic(player, request);
        return;
    }
    // 飛ばした時は頼まない（すぐゲームのカメラ）。
    if (state.skipped)
        return;
    Handoff handoff;
    handoff.showing = state.beat == FinalBeat::Show;
    handoff.settling = state.beat == FinalBeat::Settle;
    handoff.filmValid = state.filmValid;
    handoff.filmEye = state.filmEye;
    handoff.filmTarget = state.filmTarget;
    handoff.filmFov = state.filmFov;
    handoff.settleClock = state.settleClock;
    handoff.settleSeconds = final.finalSettleSeconds;
    handoff.focus = state.focus;
    Submit(handoff, player);
}

} // namespace Project_TD2_2
