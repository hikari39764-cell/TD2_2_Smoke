#include "BossHudDraw.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "HudDraw.h"

namespace Project_TD2_2::BossHudDraw {
namespace {

using HudDraw::Box;

constexpr float kTwoPi = 6.2831853f;
// 画面の縦いっぱい（切り抜きの矩形の高さ）。
constexpr float kScreenHeight = 1080.0f;
// フェーズ 2 の火の光と火の粉を、中身の右端からどれだけ先まで出すか (px)。空の溝の上では燃やさない。
constexpr float kFireOverhang = 24.0f;
// 開く時の切り抜きの、枠の端の菱形の分の余り (px)。
constexpr float kRevealMargin = 12.0f;
// 初めて出る時、透明から現れきるのは、開ききる時間のこの割合。
constexpr float kRevealFadeShare = 0.35f;
// 火の粉が上下に漂う幅 (px) と速さ。
constexpr float kEmberDrift = 1.5f;
constexpr float kEmberDriftRate = 1.7f;
// HP の減りを当てたと見る最小の量（誤差を数えない）。
constexpr float kDamageEpsilon = 1.0e-3f;
// 中身の中心の高さ（条の画布の上端から、高さに対する割合）。太さを変える時は、ここを中心に絵を縦へ縮める。
constexpr float kFillCenter = 0.688f;

float Step(float seconds, float dt) { return seconds > 0.0f ? dt / seconds : 1.0f; }

// 条に見せる割合：実際の [0, lowReal] を条の [0, lowShown] へ、[lowReal, 1] を [lowShown, 1] へ、それぞれ直線で写す
// （終わり際は実際より少なく見え、その手前は少し速く減って見える。満ちた時と空の時は実際と同じ）。
float ShownRatio(const BossHud& hud, float ratio) {
    const float real = std::clamp(hud.lowReal, 0.01f, 0.99f);
    const float shown = std::clamp(hud.lowShown, 0.0f, 0.99f);
    const float r = std::clamp(ratio, 0.0f, 1.0f);
    if (r <= real)
        return shown * (r / real);
    return shown + (1.0f - shown) * ((r - real) / (1.0f - real));
}

float FillU(const BossHud& hud, float ratio) {
    return hud.fillStart + (hud.fillEnd - hud.fillStart) * std::clamp(ratio, 0.0f, 1.0f);
}

void StepShown(BossHud& hud, const HudInput& input) {
    if (input.bossShown) {
        if (hud.introSeconds < 0.0f) {
            // 初めて出る：透明から現れながら、枠が真ん中から開く（切り抜きで見せる）。
            hud.introSeconds = 0.0f;
            hud.shown = 1.0f;
        }
        hud.shown = HudDraw::MoveToward(hud.shown, 1.0f, Step(hud.showSeconds, input.dt));
    } else {
        hud.shown = HudDraw::MoveToward(hud.shown, 0.0f, Step(hud.hideSeconds, input.dt));
    }
    if (hud.introSeconds >= 0.0f)
        hud.introSeconds = std::min(1000.0f, hud.introSeconds + input.dt);
}

// フェーズ 2 の条が満ちて戻る割合（フェーズ 1 は 1）。
float Refill(const BossHud& hud, const HudInput& input) {
    if (input.bossPhase < 2)
        return 1.0f;
    return HudDraw::EaseOut(HudDraw::Progress(input.bossPhaseSeconds, 0.0f, hud.refillSeconds));
}

void StepBar(BossHud& hud, const HudInput& input) {
    const int phase = std::max(1, input.bossPhase);
    if (phase != hud.phaseBefore) {
        // 新しい条：前の条の残りと数字を消し、空から満たし直す（満ちるのは Refill で見せる）。
        if (hud.phaseBefore != 0)
            HudBar::Reset(hud.motion, 0.0f);
        hud.phaseBefore = phase;
        hud.healthBefore = input.bossHealth;
        hud.damage = 0.0f;
        hud.damageSeconds = 1000.0f;
    }
    float limit = Refill(hud, input);
    const float sweep =
        hud.introSeconds >= 0.0f ? HudDraw::Progress(hud.introSeconds, hud.sweepDelay, hud.sweepSeconds) : 0.0f;
    limit = std::min(limit, HudDraw::EaseOut(sweep));
    HudBarTiming timing;
    timing.holdSeconds = hud.trailHoldSeconds;
    timing.shrinkSeconds = hud.trailShrinkSeconds;
    timing.growSeconds = 0.0f;
    timing.trailLeadsGrowth = false;
    const float ratio = ShownRatio(hud, HudDraw::Ratio(input.bossHealth, input.bossMaxHealth));
    HudBar::Step(hud.motion, std::min(ratio, limit), timing, input.dt);
}

void StepDamage(BossHud& hud, const HudInput& input) {
    if (input.bossHealth < hud.healthBefore - kDamageEpsilon) {
        hud.damage += hud.healthBefore - input.bossHealth;
        hud.damageSeconds = 0.0f;
        hud.damageKick = 1.0f;
    }
    hud.healthBefore = input.bossHealth;
    hud.damageSeconds = std::min(1000.0f, hud.damageSeconds + input.dt);
    hud.damageKick = std::max(0.0f, hud.damageKick - Step(hud.damagePopSeconds, input.dt));
    if (hud.damageSeconds > hud.damageHoldSeconds + hud.damageFadeSeconds)
        hud.damage = 0.0f;
}

// 続けて当てた分の数字。右端を揃え、当てた瞬間は右端の真ん中を中心に少し大きくする。
void DrawDamage(const BossHud& hud, float alpha) {
    const long value = std::lround(hud.damage);
    if (value < 1)
        return;
    const float fade = 1.0f - HudDraw::Progress(hud.damageSeconds, hud.damageHoldSeconds, hud.damageFadeSeconds);
    const std::string text = std::to_string(value);
    const auto advance = [&](char c) { return c == '1' ? hud.digitOneAdvance : hud.digitAdvance; };
    float width = 0.0f;
    for (const char c : text)
        width += advance(c);
    const float scale = 1.0f + hud.damagePop * hud.damageKick * hud.damageKick;
    const float centerY = hud.digitsTop + hud.digitHeight * 0.5f;
    float pen = hud.digitsRight - width;
    for (const char c : text) {
        const int digit = c - '0';
        const float step = advance(c);
        const Box cell{pen + (step - hud.digitCell) * 0.5f, hud.digitsTop, hud.digitCell, hud.digitHeight};
        const float u0 = static_cast<float>(digit) * 0.1f;
        HudDraw::Image(hud.digits, HudDraw::Scaled(cell, scale, hud.digitsRight, centerY), u0, u0 + 0.1f, alpha * fade);
        pen += step;
    }
}

HIKARI::Ui::Rect RevealClip(const BossHud& hud) {
    const float reveal = HudDraw::EaseOut(HudDraw::Progress(hud.introSeconds, 0.0f, hud.revealSeconds));
    if (reveal >= 1.0f)
        return {};
    const float half = (hud.barWidth * 0.5f + kRevealMargin) * std::max(reveal, 0.001f);
    return {hud.barX + hud.barWidth * 0.5f - half, 0.0f, half * 2.0f, kScreenHeight};
}

void DrawBar(const BossHud& hud, const HudInput& input, float alpha) {
    // 太さ：中身の中心の高さを変えずに、条とにじみの絵を縦へ縮める。
    const float thick = std::clamp(hud.thickness, 0.1f, 2.0f);
    const float centerY = hud.barY + hud.barHeight * kFillCenter;
    const Box bar = HudDraw::ScaledY(Box{hud.barX, hud.barY, hud.barWidth, hud.barHeight}, thick, centerY);
    const Box wash = HudDraw::ScaledY(Box{hud.washX, hud.washY, hud.washWidth, hud.washHeight}, thick, centerY);
    const HIKARI::Ui::Rect clip = RevealClip(hud);
    // 灰白だけで描く設定の間は、フェーズ 2 からの火の中身・火の光・火の粉を出さない。
    const bool two = input.bossPhase >= 2 && !hud.plainWhite;
    const float heat = two ? Refill(hud, input) : 0.0f;
    const float fill = FillU(hud, hud.motion.shown);
    // 火の光と火の粉は、燃えている所（中身の右端の少し先まで）だけに出す。
    HIKARI::Ui::Rect fire = clip;
    const float fireRight = hud.barX + hud.barWidth * fill + kFireOverhang;
    if (fire.width <= 0.0f)
        fire = {0.0f, 0.0f, fireRight, kScreenHeight};
    else
        fire.width = std::max(0.001f, std::min(fire.x + fire.width, fireRight) - fire.x);
    const float breath = 0.5f + 0.5f * std::sin(hud.clock * hud.glowBreathRate * kTwoPi);
    const float glow = 1.0f - hud.glowBreath * breath;
    const float embers = 1.0f - hud.emberFlicker * HudDraw::Flicker(hud.clock * 1.5f, 5.2f);
    const float drift = kEmberDrift * std::sin(hud.clock * kEmberDriftRate * kTwoPi);
    HudDraw::Whole(hud.twoGlow, bar, alpha * heat * glow, fire);
    HudDraw::Whole(hud.wash, wash, alpha * std::clamp(hud.washAlpha, 0.0f, 1.0f), clip);
    HudDraw::Whole(hud.groove, bar, alpha, clip);
    if (hud.motion.trail > hud.motion.shown)
        HudDraw::UpTo(hud.trail, bar, FillU(hud, hud.motion.trail), alpha, clip);
    if (hud.motion.shown > 0.0f)
        HudDraw::UpTo(two ? hud.fillTwo : hud.fillOne, bar, fill, alpha, clip);
    HudDraw::Whole(hud.twoEmbers, HudDraw::Moved(bar, 0.0f, -drift), alpha * heat * embers, fire);
    HudDraw::Whole(hud.frame, bar, alpha, clip);
}

} // namespace

void Draw(BossHud& hud, const HudInput& input) {
    hud.clock = std::fmod(hud.clock + input.dt, 3600.0f);
    StepShown(hud, input);
    StepBar(hud, input);
    StepDamage(hud, input);
    if (!(hud.shown > 0.0f) || hud.introSeconds < 0.0f)
        return;
    const float alpha = HudDraw::Ease(hud.shown) *
                        HudDraw::Ease(HudDraw::Progress(hud.introSeconds, 0.0f, hud.revealSeconds * kRevealFadeShare));
    DrawBar(hud, input, alpha);
    DrawDamage(hud, alpha);
}

} // namespace Project_TD2_2::BossHudDraw
