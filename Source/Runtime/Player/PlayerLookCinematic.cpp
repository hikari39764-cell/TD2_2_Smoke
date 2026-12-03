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

} // namespace Project_TD2_2::PlayerLookCinematic
