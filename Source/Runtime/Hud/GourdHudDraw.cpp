#include <algorithm>
#include <cmath>

#include "HudDraw.h"
#include "PlayerHudDraw.h"

namespace Project_TD2_2::PlayerHudDraw {
namespace {

using HudDraw::Box;

// 回復の印の数（絵が 3 つ）。
constexpr int kHealSlots = 3;
// 使った瞬間の光が消えるまでの秒は、印が消える秒のこの割合。光は灯りの絵を重ねて出す（この濃さで）。
constexpr float kHealFlashShare = 0.5f;
constexpr float kHealFlashStrength = 0.8f;

float Step(float seconds, float dt) { return seconds > 0.0f ? dt / seconds : 1.0f; }

void StepHeals(PlayerHud& hud, const HudInput& input) {
    const int charges = std::clamp(input.healCharges, 0, kHealSlots);
    if (hud.healsBefore < 0) {
        for (int i = 0; i < kHealSlots; ++i)
            hud.healLit[i] = i < charges ? 1.0f : 0.0f;
        hud.healsBefore = charges;
        return;
    }
    // 使った印は上の（番号の大きい）方から消える。
    for (int i = charges; i < hud.healsBefore; ++i)
        hud.healFlash[i] = 1.0f;
    hud.healsBefore = charges;
    for (int i = 0; i < kHealSlots; ++i) {
        const bool lit = i < charges;
        const float seconds = lit ? hud.healLightSeconds : hud.healSpentSeconds;
        hud.healLit[i] = HudDraw::MoveToward(hud.healLit[i], lit ? 1.0f : 0.0f, Step(seconds, input.dt));
        hud.healFlash[i] = std::max(0.0f, hud.healFlash[i] - Step(hud.healSpentSeconds * kHealFlashShare, input.dt));
    }
}

const HIKARI::Texture& HealImage(const PlayerHud& hud, int slot, bool lit) {
    if (slot == 0)
        return lit ? hud.healOn1 : hud.healOff1;
    if (slot == 1)
        return lit ? hud.healOn2 : hud.healOff2;
    return lit ? hud.healOn3 : hud.healOff3;
}

void DrawHeals(const PlayerHud& hud, const Box& box, float alpha) {
    for (int i = 0; i < kHealSlots; ++i) {
        HudDraw::Whole(HealImage(hud, i, false), box, alpha);
        HudDraw::Whole(HealImage(hud, i, true), box, alpha * hud.healLit[i]);
        HudDraw::Whole(HealImage(hud, i, true), box, alpha * hud.healFlash[i] * kHealFlashStrength);
    }
}

// 口から横へ噴く火。長さは火弾の残り時間で縮み、始まった瞬間は少し伸びる。根元（左端）は栓の下に隠す。
void DrawFlame(const PlayerHud& hud, float remain, float alpha, float slide) {
    const int frames = std::max(1, hud.flameFrames);
    const int frame = static_cast<int>(std::floor(hud.clock * std::max(0.0f, hud.flameFps))) % frames;
    const float length = std::max(hud.flameMinLength, remain) * (1.0f + hud.flameBurst * hud.flameKick);
    const Box box{hud.flameX - slide, hud.flameY, hud.flameWidth * length, hud.flameHeight};
    const float cell = 1.0f / static_cast<float>(frames);
    HudDraw::Image(hud.flameImage, box, cell * static_cast<float>(frame), cell * static_cast<float>(frame + 1), alpha);
}

} // namespace

void StepGourd(PlayerHud& hud, const HudInput& input) {
    const float target = HudDraw::Ratio(input.gourdSmoke, input.gourdCapacity);
    if (hud.smoke < 0.0f || target < hud.smoke)
        hud.smoke = target;
    else
        hud.smoke = HudDraw::MoveToward(hud.smoke, target, Step(hud.smokeRiseSeconds, input.dt));
    const bool fireShot = input.fireShotSeconds > 0.0f;
    hud.fire = HudDraw::MoveToward(hud.fire, fireShot ? 1.0f : 0.0f, Step(hud.fireFadeSeconds, input.dt));
    if (fireShot && !hud.fireShotBefore)
        hud.flameKick = 1.0f;
    hud.fireShotBefore = fireShot;
    hud.flameKick = std::max(0.0f, hud.flameKick - Step(hud.flameBurstSeconds, input.dt));
    StepHeals(hud, input);
}

void DrawGourd(const PlayerHud& hud, const HudInput& input, float alpha, float slide) {
    const Box box{hud.gourdX - slide, hud.gourdY, hud.gourdWidth, hud.gourdHeight};
    const float fill = hud.gourdFillStart + (hud.gourdFillEnd - hud.gourdFillStart) * std::clamp(hud.smoke, 0.0f, 1.0f);
    const float remain = HudDraw::Ratio(input.fireShotSeconds, input.fireShotDuration);
    // 外の火の光は、火弾の残り時間の割合で薄くなる。
    const float glow = remain * (1.0f - hud.burnFlicker * HudDraw::Flicker(hud.clock, 4.1f));
    float full = 0.0f;
    if (hud.fullFlashSeconds > 0.0f && input.gourdBlocked > 0.0f && input.gourdBlocked < hud.fullFlashSeconds)
        full = 1.0f - input.gourdBlocked / hud.fullFlashSeconds;
    float dry = 0.0f;
    if (!hud.dryFireStamina && hud.dryFlashSeconds > 0.0f && hud.dryFireSeconds < hud.dryFlashSeconds)
        dry = 1.0f - hud.dryFireSeconds / hud.dryFlashSeconds;

    HudDraw::Whole(hud.gourdWash, box, alpha);
    HudDraw::Whole(hud.gourdFireGlow, box, alpha * hud.fire * glow);
    HudDraw::Whole(hud.gourdEmpty, box, alpha);
    if (hud.smoke > 0.0f) {
        HudDraw::UpTo(hud.gourdSmoke, box, fill, alpha * (1.0f - hud.fire));
        HudDraw::UpTo(hud.gourdFire, box, fill, alpha * hud.fire);
    }
    HudDraw::Whole(hud.gourdFullFlash, box, alpha * full);
    HudDraw::Whole(hud.gourdRim, box, alpha);
    HudDraw::Whole(hud.gourdRimFire, box, alpha * hud.fire);
    DrawFlame(hud, remain, alpha * hud.fire, slide);
    HudDraw::Whole(hud.gourdCork, box, alpha);
    DrawHeals(hud, box, alpha);
    HudDraw::Whole(hud.gourdDryFlash, box, alpha * dry);
}

} // namespace Project_TD2_2::PlayerHudDraw
