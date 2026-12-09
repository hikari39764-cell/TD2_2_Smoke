#include "PlayerHudDraw.h"

#include <algorithm>
#include <cmath>

#include "HudDraw.h"

namespace Project_TD2_2::PlayerHudDraw {
namespace {

using HudDraw::Box;

constexpr float kTwoPi = 6.2831853f;
// 減った瞬間の横揺れの速さ（1 秒の往復の数）。
constexpr float kShakeRate = 14.0f;
// 火の粉が上下に漂う幅 (px) と速さ。
constexpr float kEmberDrift = 1.5f;
constexpr float kEmberDriftRate = 2.1f;

float FillU(float start, float end, float ratio) { return start + (end - start) * std::clamp(ratio, 0.0f, 1.0f); }

void StepShown(PlayerHud& hud, bool target, float dt) {
    const float seconds = target ? hud.showSeconds : hud.hideSeconds;
    const float step = seconds > 0.0f ? dt / seconds : 1.0f;
    hud.shown = HudDraw::MoveToward(hud.shown, target ? 1.0f : 0.0f, step);
}

void StepDryFire(PlayerHud& hud, const HudInput& input) {
    if (!hud.dryFirePrimed || input.shotDryFires < hud.seenDryFires) {
        hud.dryFirePrimed = true;
        hud.seenDryFires = input.shotDryFires;
        return;
    }
    if (input.shotDryFires != hud.seenDryFires) {
        // 足りないのは、砲撃の見方と同じ順（スタミナが先）で決める。
        hud.seenDryFires = input.shotDryFires;
        hud.dryFireSeconds = 0.0f;
        hud.dryFireStamina = !(input.playerStamina > 0.0f);
        return;
    }
    hud.dryFireSeconds = std::min(1000.0f, hud.dryFireSeconds + input.dt);
}

void StepBars(PlayerHud& hud, const HudInput& input) {
    HudBarTiming health;
    health.holdSeconds = hud.trailHoldSeconds;
    health.shrinkSeconds = hud.trailShrinkSeconds;
    health.growSeconds = hud.healGrowSeconds;
    health.hitSeconds = hud.hitShakeSeconds;
    HudBar::Step(hud.hpMotion, HudDraw::Ratio(input.playerHealth, input.playerMaxHealth), health, input.dt);
    HudBarTiming stamina;
    stamina.holdSeconds = hud.staminaTrailHoldSeconds;
    stamina.shrinkSeconds = hud.staminaTrailShrinkSeconds;
    stamina.growSeconds = 0.0f;
    stamina.trailLeadsGrowth = false;
    HudBar::Step(hud.staminaMotion, HudDraw::Ratio(input.playerStamina, input.playerMaxStamina), stamina, input.dt);
    const float burnStep = hud.burnFadeSeconds > 0.0f ? input.dt / hud.burnFadeSeconds : 1.0f;
    hud.burn = HudDraw::MoveToward(hud.burn, input.playerBurn > 0.0f ? 1.0f : 0.0f, burnStep);
}

// 減った瞬間の横揺れ (px)。HP とスタミナが一緒に揺れる。
float HitShake(const PlayerHud& hud) {
    const float k = hud.hpMotion.hit * hud.hpMotion.hit;
    return hud.hitShake * k * std::sin(hud.clock * kShakeRate * kTwoPi);
}

// HP が少ない時の、中身の脈打ち（1 が濃いまま）。
float LowHealthPulse(const PlayerHud& hud) {
    const float ratio = hud.hpMotion.shown;
    if (!(hud.lowHealthRatio > 0.0f) || ratio > hud.lowHealthRatio || ratio <= 0.0f)
        return 1.0f;
    const float wave = 0.5f + 0.5f * std::cos(hud.clock * hud.lowHealthPulseRate * kTwoPi);
    return 1.0f - hud.lowHealthPulse * (1.0f - wave);
}

void DrawHealth(const PlayerHud& hud, float alpha, float dx) {
    const Box box{hud.hpX + dx, hud.hpY, hud.hpWidth, hud.hpHeight};
    const float fill = FillU(hud.hpFillStart, hud.hpFillEnd, hud.hpMotion.shown);
    const float trail = FillU(hud.hpFillStart, hud.hpFillEnd, hud.hpMotion.trail);
    const float glow = 1.0f - hud.burnFlicker * HudDraw::Flicker(hud.clock, 0.7f);
    const float embers = 1.0f - hud.burnFlicker * HudDraw::Flicker(hud.clock * 1.6f, 2.3f);
    const float drift = kEmberDrift * std::sin(hud.clock * kEmberDriftRate * kTwoPi);
    HudDraw::Whole(hud.hpBurnGlow, box, alpha * hud.burn * glow);
    HudDraw::Whole(hud.hpWash, box, alpha);
    HudDraw::Whole(hud.hpGroove, box, alpha);
    if (hud.hpMotion.trail > hud.hpMotion.shown)
        HudDraw::UpTo(hud.hpTrail, box, trail, alpha);
    if (hud.hpMotion.shown > 0.0f) {
        HudDraw::UpTo(hud.hpFill, box, fill, alpha * LowHealthPulse(hud), {}, hud.hpBrightness);
        HudDraw::UpTo(hud.hpBurn, box, fill, alpha * hud.burn);
    }
    HudDraw::Whole(hud.hpBurnEmbers, HudDraw::Moved(box, 0.0f, -drift), alpha * hud.burn * embers);
    HudDraw::Whole(hud.hpFrame, box, alpha);
}

void DrawStamina(const PlayerHud& hud, float alpha, float dx) {
    const Box box{hud.staminaX + dx, hud.staminaY, hud.staminaWidth, hud.staminaHeight};
    const float fill = FillU(hud.staminaFillStart, hud.staminaFillEnd, hud.staminaMotion.shown);
    const float trail = FillU(hud.staminaFillStart, hud.staminaFillEnd, hud.staminaMotion.trail);
    HudDraw::Whole(hud.staminaWash, box, alpha);
    HudDraw::Whole(hud.staminaGroove, box, alpha);
    if (hud.staminaMotion.trail > hud.staminaMotion.shown)
        HudDraw::UpTo(hud.staminaTrail, box, trail, alpha);
    if (hud.staminaMotion.shown > 0.0f)
        HudDraw::UpTo(hud.staminaFill, box, fill, alpha, {}, hud.staminaBrightness);
    if (hud.dryFireStamina && hud.dryFlashSeconds > 0.0f && hud.dryFireSeconds < hud.dryFlashSeconds)
        HudDraw::Whole(hud.staminaDryFlash, box, alpha * (1.0f - hud.dryFireSeconds / hud.dryFlashSeconds));
}

} // namespace

void Draw(PlayerHud& hud, const HudInput& input) {
    hud.clock = std::fmod(hud.clock + input.dt, 3600.0f);
    StepShown(hud, input.playerShown, input.dt);
    StepDryFire(hud, input);
    StepBars(hud, input);
    StepGourd(hud, input);
    if (!(hud.shown > 0.0f))
        return;
    const float alpha = HudDraw::Ease(hud.shown);
    const float slide = (1.0f - HudDraw::EaseOut(hud.shown)) * hud.showSlide;
    const float shake = HitShake(hud);
    DrawHealth(hud, alpha, shake - slide);
    DrawStamina(hud, alpha, shake - slide);
    DrawGourd(hud, input, alpha, slide);
}

} // namespace Project_TD2_2::PlayerHudDraw
