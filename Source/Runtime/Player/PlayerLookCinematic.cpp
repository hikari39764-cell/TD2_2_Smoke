#include "PlayerLookCinematic.h"

#include <algorithm>

#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2::PlayerLookCinematic {

bool Step(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look) {
    const bool wanted = !look.cinematicClip.empty() && look.cinematicClip != look.cinematicFailed;
    if (!wanted) {
        if (!look.cinematicLayered.empty()) {
            (void)animation.ClearMaskedPoseLayer(handle, std::max(0.0f, look.cinematicBlendOut));
            look.cinematicLayered.clear();
        }
        return false;
    }
    // 上半身の重ねと同じく毎フレーム置き直す（同じクリップのままなら混ぜ直さない。替えた時だけ混ぜる）。
    const float time = VectorMath::Clamp01(look.cinematicNormalized);
    if (!animation.SetMaskedPoseLayer(handle, look.cinematicClip, look.cinematicNode, time, 1.0f,
                                      look.layerBlendSeconds)) {
        look.cinematicFailed = look.cinematicClip;
        GameLog::WarnBounded<200>("PlayerLook", "[PlayerLook] 演出のクリップ %s を流せません（模型に無い？）",
                                  look.cinematicClip.c_str());
        return false;
    }
    if (look.cinematicLayered != look.cinematicClip)
        GameLog::InfoBounded<160>("PlayerLook", "CinematicClip clip=%s time=%.3f", look.cinematicClip.c_str(),
                                  static_cast<double>(time));
    look.cinematicLayered = look.cinematicClip;
    // 重ねは骨格に 1 つ：上半身の重ねは演出のクリップに置き換わった（外す時に上半身の重ねを消し直さない）。
    look.layerClip.clear();
    return true;
}

bool StepCarry(PlayerLook& look, float dt) {
    const auto ramp = [](float x, float a, float b) {
        return b <= a ? (x >= a ? 1.0f : 0.0f) : VectorMath::Clamp01((x - a) / (b - a));
    };
    const float time = VectorMath::Clamp01(look.cinematicNormalized);
    look.carryDriven = false;
    look.aiming = false;
    float right = 0.0f;
    bool holding = false;
    if (look.cinematicClip == look.attackClip || look.cinematicClip == look.absorbClip) {
        holding = true;
        look.aiming = look.cinematicAim;
    } else if (look.cinematicClip == look.sheatheClip) {
        look.carryDriven = true;
        look.carryTarget = 1.0f - ramp(time, look.sheatheReleaseTime,
                                       look.sheatheReleaseTime + std::max(0.0f, look.healCarryWidth));
        right = ramp(time, look.sheatheOneHandFrom, look.sheatheOneHandFrom + std::max(0.0f, look.handShiftWidth));
        holding = look.carryTarget > 0.0f;
    } else if (!look.pourClip.empty() && look.cinematicClip == look.pourClip) {
        // 右手で背中から取り、口を下へ向けて注ぎ、跳ぶ手前で背中へ戻す。
        const float width = std::max(0.0f, look.pourCarryWidth);
        look.carryDriven = true;
        look.carryTarget = ramp(time, look.pourGrabTime, look.pourGrabTime + width) *
                           (1.0f - ramp(time, look.pourStowTime, look.pourStowTime + width));
        right = 1.0f;
        holding = look.carryTarget > 0.0f;
        look.aiming = look.cinematicAim && holding;
    }
    // 右手だけに置く度合いは、手に見えている間は gourdCarrySeconds で寄せる（背中にある間はすぐ合わせる）。
    const float step = look.gourdCarrySeconds > 0.0f ? dt / look.gourdCarrySeconds : 1.0f;
    look.rightHand = look.carry <= 0.0f      ? right
                     : look.rightHand < right ? std::min(right, look.rightHand + step)
                                              : std::max(right, look.rightHand - step);
    return holding;
}

} // namespace Project_TD2_2::PlayerLookCinematic
