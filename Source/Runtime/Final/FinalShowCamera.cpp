#include "FinalShowCamera.h"

#include "../BossBody/BossCinematicShared.h"
#include "../Common/VectorMath.h"
#include "../Player/PlayerRules.h"

namespace Project_TD2_2 {

void FinalShowCamera::Update(const FinalPhase& final, Player& player) {
    const FinalPhaseState& state = final.state;
    // 確かめ用：済みの後も、ゲームのカメラを大蛇の頭へ向け続ける（姿勢はゲームのカメラのまま。重み 1）。
    if (state.beat == FinalBeat::Done && final.testFaceSerpent) {
        PlayerCinematicRequest request;
        request.gameWeight = 1.0f;
        request.focus = state.focus;
        PlayerRules::RequestCinematic(player, request);
        return;
    }
    // 演技の間も、同じ頼みを重み 0 で出しておく（資産を止めた tick に初めて頼むと、1 フレームだけゲームのカメラの素の
    // 画が出る。変わり目の演出と同じ）。飛ばした時は頼まない（すぐゲームのカメラ）。
    const bool show = state.beat == FinalBeat::Show;
    if ((!show && state.beat != FinalBeat::Settle) || !state.filmValid || state.skipped)
        return;
    const float u = show ? 0.0f : BossCinematicShared::SettleBySeconds(state.settleClock, final.finalSettleSeconds);
    PlayerCinematicRequest request;
    request.eye = state.filmEye;
    request.target = state.filmTarget;
    request.fovRadians = state.filmFov;
    request.gameWeight = VectorMath::Smootherstep(u);
    request.focus = state.focus;
    PlayerRules::RequestCinematic(player, request);
}

} // namespace Project_TD2_2
