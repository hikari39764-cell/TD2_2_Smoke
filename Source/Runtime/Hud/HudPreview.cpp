#include "HudPreview.h"

#include <algorithm>
#include <cmath>

namespace Project_TD2_2 {
namespace {

// 見本の値。プレイヤーの値は最大 100 として、設計稿の状態の割合にする（HP 62・受ける前 71、スタミナ 85、煙 70、
// 回復の残り 2）。ボスは最大 1000 で、受ける前 924 → 受けた後 710（数字は 214）、フェーズ 2 は 840。
constexpr float kPlayerMax = 100.0f;
constexpr float kHealth = 62.0f;
constexpr float kHealthBefore = 71.0f;
constexpr float kStamina = 85.0f;
constexpr float kSmoke = 70.0f;
constexpr float kSmokeShort = 10.0f;
constexpr int kHeals = 2;
constexpr float kBossMax = 1000.0f;
constexpr float kBossHealth = 710.0f;
constexpr float kBossBefore = 924.0f;
constexpr float kBossTwo = 840.0f;
constexpr float kBurnSeconds = 5.0f;
// 火弾の長さと、繰り返しの中で残りが減りきる割合（1 → 0.3）、火弾が切れている始めの秒（始まりの伸びを見せる）。
constexpr float kFireDuration = 8.0f;
constexpr float kFireSpent = 0.7f;
constexpr float kFireGap = 0.3f;
// 繰り返しの始めから、受ける・光る瞬間までの秒。
constexpr float kHitAt = 0.15f;
// 決着の見本は、やり直しの覆いへ沈まないよう、やり直しをずっと先にする。
constexpr float kNeverRestart = 1.0e6f;

void Base(HudInput& input, float clock) {
    input.playerMaxHealth = kPlayerMax;
    input.playerHealth = kHealth;
    input.playerMaxStamina = kPlayerMax;
    input.playerStamina = kStamina;
    input.healCharges = kHeals;
    input.playerBurn = 0.0f;
    input.gourdCapacity = kPlayerMax;
    input.gourdSmoke = kSmoke;
    input.fireShotSeconds = 0.0f;
    input.fireShotDuration = kFireDuration;
    input.gourdBlocked = 0.0f;
    input.bossMaxHealth = kBossMax;
    input.bossHealth = kBossHealth;
    input.bossPhase = 1;
    input.bossPhaseSeconds = clock;
    input.playerShown = true;
    input.bossShown = true;
    input.phase = FlowPhase::Fighting;
    input.restartSeconds = kNeverRestart;
}

} // namespace

void HudPreviewRules::Apply(HudPreview& preview, HudInput& input) {
    if (preview.state != preview.stateBefore) {
        preview.stateBefore = preview.state;
        preview.clock = 0.0f;
    }
    if (preview.state <= 0)
        return;
    const float repeat = std::max(0.5f, preview.repeatSeconds);
    const float before = preview.clock;
    preview.clock = std::fmod(preview.clock + input.dt, repeat * 1000.0f);
    const float cycle = std::fmod(preview.clock, repeat);
    const bool hit = cycle >= kHitAt;
    // この繰り返しの「受ける瞬間」を、このフレームで過ぎたか。
    const bool hitNow = std::floor((before - kHitAt) / repeat) != std::floor((preview.clock - kHitAt) / repeat);
    Base(input, preview.clock);
    switch (preview.state) {
    case 1:
        input.playerHealth = hit ? kHealth : kHealthBefore;
        input.bossHealth = hit ? kBossHealth : kBossBefore;
        break;
    case 2: {
        const float remain = 1.0f - kFireSpent * std::clamp((cycle - kFireGap) / (repeat - kFireGap), 0.0f, 1.0f);
        input.fireShotSeconds = cycle < kFireGap ? 0.0f : kFireDuration * remain;
        break;
    }
    case 3: input.playerBurn = kBurnSeconds; break;
    case 4:
        input.bossPhase = 2;
        input.bossHealth = kBossTwo;
        break;
    case 5:
        input.gourdSmoke = kPlayerMax;
        input.gourdBlocked = hit ? cycle - kHitAt : 0.0f;
        break;
    case 6:
    case 7:
        input.gourdSmoke = preview.state == 6 ? kSmokeShort : kSmoke;
        input.playerStamina = preview.state == 7 ? 0.0f : kStamina;
        if (hitNow)
            ++preview.dryFires;
        break;
    case 8:
    case 9:
        input.phase = preview.state == 8 ? FlowPhase::Lost : FlowPhase::Won;
        input.playerShown = false;
        input.bossShown = false;
        break;
    default: break;
    }
    input.shotDryFires = preview.dryFires;
}

} // namespace Project_TD2_2
