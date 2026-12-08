#include "HudBar.h"

#include <algorithm>

#include "HudDraw.h"

namespace Project_TD2_2 {
namespace {

// 割合の揺れ（数値の誤差）を、増えた・減ったと見ない幅。
constexpr float kChangeEpsilon = 1.0e-4f;

void StepTrail(HudBarMotion& motion, const HudBarTiming& timing, float dt) {
    if (motion.holdLeft > 0.0f) {
        motion.holdLeft -= dt;
        if (motion.holdLeft <= 0.0f) {
            motion.shrinkFrom = motion.trail;
            motion.shrinkSeconds = 0.0f;
        }
    } else if (motion.shrinkSeconds >= 0.0f) {
        motion.shrinkSeconds += dt;
        const float k = HudDraw::Progress(motion.shrinkSeconds, 0.0f, timing.shrinkSeconds);
        motion.trail = motion.shrinkFrom + (motion.shown - motion.shrinkFrom) * HudDraw::Ease(k);
        if (k >= 1.0f)
            motion.shrinkSeconds = -1.0f;
    }
    motion.trail = std::max(motion.trail, motion.shown);
}

} // namespace

void HudBar::Step(HudBarMotion& motion, float ratio, const HudBarTiming& timing, float dt) {
    const float value = std::clamp(ratio, 0.0f, 1.0f);
    if (!motion.primed) {
        Reset(motion, value);
        motion.primed = true;
        return;
    }
    if (value < motion.last - kChangeEpsilon) {
        // 減った：中身はすぐに減らし、残りを止めておく（止めている間にまた減ったら、止める時間を数え直す）。
        motion.trail = std::max(motion.trail, motion.shown);
        motion.shown = std::min(motion.shown, value);
        motion.holdLeft = timing.holdSeconds;
        motion.shrinkSeconds = -1.0f;
        motion.hit = 1.0f;
    } else if (value > motion.last + kChangeEpsilon && timing.trailLeadsGrowth) {
        motion.trail = std::max(motion.trail, value);
    }
    motion.last = value;
    if (motion.shown < value) {
        const float step = timing.growSeconds > 0.0f ? dt / timing.growSeconds : 1.0f;
        motion.shown = std::min(value, motion.shown + step);
    } else {
        motion.shown = value;
    }
    StepTrail(motion, timing, dt);
    motion.hit = timing.hitSeconds > 0.0f ? std::max(0.0f, motion.hit - dt / timing.hitSeconds) : 0.0f;
}

void HudBar::Reset(HudBarMotion& motion, float ratio) {
    const float value = std::clamp(ratio, 0.0f, 1.0f);
    motion.shown = value;
    motion.trail = value;
    motion.last = value;
    motion.holdLeft = 0.0f;
    motion.shrinkSeconds = -1.0f;
    motion.hit = 0.0f;
}

} // namespace Project_TD2_2
