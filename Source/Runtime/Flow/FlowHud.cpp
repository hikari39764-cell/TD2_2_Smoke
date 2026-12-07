#include "FlowHud.h"

#include <algorithm>
#include <cmath>

#include "../Common/FieldValues.h"
#include "../Common/UiLayout.h"
#include "../Ui/SpriteText.h"

namespace Project_TD2_2 {
namespace {

using UiLayout::kReferenceWidth;
using UiLayout::kSolidTexture;
// 矩形ごとの識別（同じ矩形は毎フレーム同じ番号）。
constexpr uint64_t kIdPlayerBack = 0x10;
constexpr uint64_t kIdHealth = 0x11;
constexpr uint64_t kIdStaminaBack = 0x12;
constexpr uint64_t kIdStamina = 0x13;
constexpr uint64_t kIdSmokeBack = 0x14;
constexpr uint64_t kIdSmoke = 0x15;
constexpr uint64_t kIdFireShotBack = 0x16;
constexpr uint64_t kIdFireShot = 0x17;
constexpr uint64_t kIdSmokeTick = 0x30;
constexpr uint64_t kIdBossBack = 0x20;
constexpr uint64_t kIdBoss = 0x21;
constexpr uint64_t kIdHealSquare = 0x100;
constexpr uint64_t kIdFade = 0x1000;
// 重ね順。底、中身、小さな印、画面全体の色の順に上へ。
constexpr int kOrderBack = 0;
constexpr int kOrderFill = 1;
constexpr int kOrderMark = 2;
constexpr int kOrderFade = 100;

bool Rect(const HIKARI::UiView& ui, uint64_t id, int order, float x, float y, float width, float height,
          HIKARI::GameProjectFloat3 color, float opacity, uint32_t flags = 0u) {
    if (width <= 0.0f || height <= 0.0f)
        return true;
    HIKARI::GameProjectUiSpriteRequest request{};
    request.sourceId = id;
    request.order = order;
    request.flags = flags;
    request.x = x;
    request.y = y;
    request.width = width;
    request.height = height;
    request.tint = {color.x, color.y, color.z, opacity};
    return ui.SubmitSprite(kSolidTexture, request);
}

float Ratio(float value, float maximum) { return maximum > 0.0f ? std::clamp(value / maximum, 0.0f, 1.0f) : 0.0f; }

// 煙の条の色。満杯で吸おうとした直後（Gourd.Blocked が 0〜smokeBlockedFlashSeconds の間）は、光る色から元の色へ戻す。
HIKARI::GameProjectFloat3 SmokeColor(const Flow& flow, const FlowHudValues& values, bool fireShot) {
    const HIKARI::GameProjectFloat3 base = fireShot ? ToGP(flow.fireSmokeColor) : ToGP(flow.smokeColor);
    const float flash = flow.smokeBlockedFlashSeconds;
    if (!(values.gourdBlocked > 0.0f) || !(flash > 0.0f) || values.gourdBlocked >= flash)
        return base;
    const float k = 1.0f - values.gourdBlocked / flash;
    const HIKARI::GameProjectFloat3 lit = ToGP(flow.smokeBlockedColor);
    return {base.x + (lit.x - base.x) * k, base.y + (lit.y - base.y) * k, base.z + (lit.z - base.z) * k};
}

// 煙の条の目盛り：1 発ぶんの煙ごとに、条の上へ細い線を引く（両端には引かない）。
bool SmokeTicks(const HIKARI::UiView& ui, const Flow& flow, const FlowHudValues& values, float y) {
    // 条がこれより多く割れる時は、線が詰まって読めないので引かない。
    constexpr int kMaxParts = 12;
    if (!flow.smokeBarTicks || !(values.shotSmokeCost > 0.0f) || !(values.gourdCapacity > values.shotSmokeCost))
        return true;
    const int parts = static_cast<int>(std::ceil(values.gourdCapacity / values.shotSmokeCost - 0.001f));
    if (parts > kMaxParts)
        return true;
    bool accepted = true;
    for (int index = 1; index < parts; ++index) {
        const float at = values.shotSmokeCost * static_cast<float>(index) / values.gourdCapacity;
        const float x = flow.playerBarX + flow.playerBarWidth * at - flow.smokeBarTickWidth * 0.5f;
        accepted = Rect(ui, kIdSmokeTick + static_cast<uint64_t>(index), kOrderMark, x, y, flow.smokeBarTickWidth,
                        flow.smokeBarHeight, ToGP(flow.smokeBarTickColor), flow.smokeBarTickOpacity) &&
                   accepted;
    }
    return accepted;
}

// 空撃ちの直後に、条の底を光らせる強さ（1 → 0。光らせない条・時間が過ぎた後は 0）。
float DryFireFlash(const Flow& flow, const FlowHudValues& values, bool staminaBar) {
    const float seconds = flow.dryFireFlashSeconds;
    if (!(seconds > 0.0f) || values.dryFireStamina != staminaBar || values.dryFireSeconds >= seconds)
        return 0.0f;
    return 1.0f - std::max(0.0f, values.dryFireSeconds) / seconds;
}

// 底の上に、割合だけの長さの中身を重ねる。flash（0〜1）の分だけ、底を空撃ちの色へ寄せて濃くする。
bool Bar(const HIKARI::UiView& ui, const Flow& flow, uint64_t backId, uint64_t fillId, float x, float y, float width,
         float height, float ratio, HIKARI::GameProjectFloat3 color, float flash = 0.0f) {
    const HIKARI::GameProjectFloat3 base = ToGP(flow.backColor);
    const HIKARI::GameProjectFloat3 lit = ToGP(flow.dryFireFlashColor);
    const bool back =
        Rect(ui, backId, kOrderBack, x, y, width, height,
             {base.x + (lit.x - base.x) * flash, base.y + (lit.y - base.y) * flash, base.z + (lit.z - base.z) * flash},
             flow.backOpacity + (1.0f - flow.backOpacity) * flash);
    const bool fill = Rect(ui, fillId, kOrderFill, x, y, width * ratio, height, color, 1.0f);
    return back && fill;
}

} // namespace

bool FlowHud::DrawPlayer(const HIKARI::UiView& ui, const Flow& flow, const FlowHudValues& values) {
    // 左上は HP、煙、スタミナの順に下へ積む。回復の印は左下。
    const float healthY = flow.playerBarTop;
    const float smokeY = healthY + flow.healthBarHeight + flow.barGap;
    const float staminaY = smokeY + flow.smokeBarHeight + flow.barGap;
    const float healY = flow.healSquareBottom - flow.healSquareSize;
    bool accepted = Bar(ui, flow, kIdPlayerBack, kIdHealth, flow.playerBarX, healthY, flow.playerBarWidth,
                        flow.healthBarHeight, Ratio(values.playerHealth, values.playerMaxHealth),
                        values.playerBurn > 0.0f ? ToGP(flow.burningHealthColor) : ToGP(flow.healthColor));
    accepted = Bar(ui, flow, kIdStaminaBack, kIdStamina, flow.playerBarX, staminaY, flow.playerBarWidth,
                   flow.staminaBarHeight, Ratio(values.playerStamina, values.playerMaxStamina), ToGP(flow.staminaColor),
                   DryFireFlash(flow, values, true)) &&
               accepted;
    // 火弾の間は、煙の条の色を変え、すぐ下に残り時間の細い条を出す（文字は出さない）。
    const bool fireShot = values.fireShotSeconds > 0.0f;
    accepted = Bar(ui, flow, kIdSmokeBack, kIdSmoke, flow.playerBarX, smokeY, flow.playerBarWidth, flow.smokeBarHeight,
                   Ratio(values.gourdSmoke, values.gourdCapacity), SmokeColor(flow, values, fireShot),
                   DryFireFlash(flow, values, false)) &&
               accepted;
    accepted = SmokeTicks(ui, flow, values, smokeY) && accepted;
    if (fireShot) {
        accepted = Bar(ui, flow, kIdFireShotBack, kIdFireShot, flow.playerBarX,
                       smokeY + flow.smokeBarHeight + flow.fireShotBarGap, flow.playerBarWidth, flow.fireShotBarHeight,
                       Ratio(values.fireShotSeconds, values.fireShotDuration), ToGP(flow.fireSmokeColor)) &&
                   accepted;
    }
    for (int index = 0; index < values.healCharges; ++index) {
        const float x = flow.healSquareX + static_cast<float>(index) * (flow.healSquareSize + flow.barGap);
        accepted = Rect(ui, kIdHealSquare + static_cast<uint64_t>(index), kOrderFill, x, healY, flow.healSquareSize,
                        flow.healSquareSize, ToGP(flow.healColor), 1.0f) &&
                   accepted;
    }
    return accepted;
}

bool FlowHud::DrawBoss(const HIKARI::UiView& ui, const Flow& flow, const FlowHudValues& values) {
    const float x = (kReferenceWidth - flow.bossBarWidth) * 0.5f;
    // 2 本目は、1 本目が空になった時から bossRefillSeconds 秒かけて左から満ちる（その間の HP は満ちた値なので、満ちた
    // 長さで切る。満ちきった後は HP の割合のまま）。
    const bool second = values.bossPhase >= 2;
    float ratio = Ratio(values.bossHealth, values.bossMaxHealth);
    if (second && flow.bossRefillSeconds > 0.0f)
        ratio = std::min(ratio, std::clamp(values.bossPhaseSeconds / flow.bossRefillSeconds, 0.0f, 1.0f));
    return Bar(ui, flow, kIdBossBack, kIdBoss, x, flow.bossBarTop, flow.bossBarWidth, flow.bossBarHeight, ratio,
               second ? ToGP(flow.bossPhaseTwoColor) : ToGP(flow.bossPhaseOneColor));
}

void FlowHud::DrawBossName(SpriteFont& font, const Flow& flow, float alpha) {
    if (!(flow.bossNameSize > 0.0f) || !(alpha > 0.0f))
        return;
    const float x = (kReferenceWidth - flow.bossBarWidth) * 0.5f;
    const float y = flow.bossBarTop - flow.bossNameGap - flow.bossNameSize;
    const HIKARI::GameProjectFloat3 color = ToGP(flow.bossNameColor);
    SpriteText::Draw(font, flow.bossName, x, y, flow.bossNameSize, {color.x, color.y, color.z, alpha});
}

bool FlowHud::DrawFade(const HIKARI::UiView& ui, const Flow& flow, float fade) {
    if (fade <= 0.0f)
        return true;
    const bool lost = flow.phase == FlowPhase::Lost;
    return Rect(ui, kIdFade, kOrderFade, 0.0f, 0.0f, 1.0f, 1.0f, lost ? ToGP(flow.loseColor) : ToGP(flow.winColor),
                fade * (lost ? flow.loseOpacity : flow.winOpacity), HIKARI::kGameProjectUiFillViewport);
}

} // namespace Project_TD2_2
