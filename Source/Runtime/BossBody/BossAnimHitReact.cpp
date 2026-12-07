#include "BossAnimHitReact.h"

#include <algorithm>

#include "HIKARI/Project/ActionViews.h"
#include "BossAnimBody.h"
#include "BossAnimRecovery.h"
#include "BossBodyComponent.h"
#include "../Boss/BossComponent.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {

namespace {

// 規則の出来事の始まりを、回数の変わり目で知る（規則は見た目へ頼まない）。気絶は気絶の状態に入った後、怯みは
// 怯みの技を始めた後だけ数える（隠していた間に過ぎた出来事で、後から流さない）。
const char* TakeCause(const Boss& boss, const BossBody& look, BossAnimBodyState& state) {
    const bool stunned = boss.stunCount != state.hitSeenStun;
    const bool flinched = boss.flinchCount != state.hitSeenFlinch;
    const bool staggered = boss.idleStaggerCount != state.hitSeenIdleStagger;
    state.hitSeenStun = boss.stunCount;
    state.hitSeenFlinch = boss.flinchCount;
    state.hitSeenIdleStagger = boss.idleStaggerCount;
    if (stunned && look.animHitOnStun && boss.state == BossState::Stunned)
        return "stun";
    if (staggered && look.animHitOnIdleStagger && boss.state == BossState::Idle && boss.idleStaggerLeft > 0)
        return "idle";
    if (flinched && look.animHitOnFlinch && boss.state == BossState::Act)
        return "flinch";
    return nullptr;
}

} // namespace

void BossAnimHitReact::Step(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& boss,
                            const BossBody& look, BossAnimBodyState& state, bool moveLayered) {
    // 下の層を待機へ戻した（流し終わりで混ぜ始めた・技や演出の層が全身を覆った）ら、受けは終わり。
    if (!state.hitClip.empty() && state.recoverClip != state.hitClip) {
        GameLog::InfoBounded<200>("Boss", "[AnimBody] HitClip end %s tick=%llu", state.hitClip.c_str(),
                                  static_cast<unsigned long long>(boss.tick));
        state.hitClip.clear();
    }
    if (!state.hitPrimed) {
        // 体を作り直した時などに、それまでの回数を新しい出来事と読まない。
        state.hitSeenStun = boss.stunCount;
        state.hitSeenFlinch = boss.flinchCount;
        state.hitSeenIdleStagger = boss.idleStaggerCount;
        state.hitPrimed = true;
        return;
    }
    const char* cause = TakeCause(boss, look, state);
    if (cause == nullptr || look.animHitClip.empty() || state.hitMissing || moveLayered ||
        boss.clockSeconds < state.hitReadySeconds)
        return;
    const float blend = std::max(0.0f, look.animHitBlendSeconds);
    if (!animation.CrossFade(handle, look.animHitClip, blend, 0u, 1u)) {
        state.hitMissing = true;
        GameLog::WarnBounded<256>("Boss", "[AnimBody] 受けのクリップ「%s」を流せません（模型に無い）",
                                  look.animHitClip.c_str());
        return;
    }
    // 打ち切った技の層は、受けへ混ぜる長さで下ろす（長く残すと、受けの始まりの勢いが技の姿に埋もれる）。
    BossAnimRecovery::Hasten(state, blend);
    state.playing = look.animHitClip;
    state.recoverClip = look.animHitClip;
    state.recoverElapsed = 0.0f;
    state.hitClip = look.animHitClip;
    state.hitReadySeconds = boss.clockSeconds + std::max(0.0f, look.animHitCooldownSeconds);
    GameLog::InfoBounded<200>("Boss", "[AnimBody] HitClip start %s cause=%s tick=%llu blend=%.2f",
                              look.animHitClip.c_str(), cause, static_cast<unsigned long long>(boss.tick),
                              static_cast<double>(blend));
}

} // namespace Project_TD2_2
