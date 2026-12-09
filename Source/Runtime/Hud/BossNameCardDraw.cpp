#include "BossNameCardDraw.h"

#include <algorithm>

#include "HudDraw.h"

namespace Project_TD2_2::BossNameCardDraw {
namespace {

// 現れていく境を描く細い帯の数（多いほど境がなめらか）。
constexpr int kEdgeStrips = 14;

// 絵の横の範囲 [u0, u1] を、box の同じ所へ、色 tint・不透明度 alpha で描く。
void Slice(const HIKARI::Texture& image, const HudDraw::Box& box, float u0, float u1, const HIKARI::Color& tint,
           float alpha) {
    if (!(alpha > 0.002f) || !(u1 > u0))
        return;
    HIKARI::Ui::ImageStyle style{};
    style.tint = {tint.r, tint.g, tint.b, std::min(alpha * tint.a, 1.0f)};
    style.u0 = u0;
    style.u1 = u1;
    (void)HIKARI::Ui::Image(image, box.x + box.width * u0, box.y, box.width * (u1 - u0), box.height, style);
}

// 左から右へ現れていく絵：境 edge（0〜1+soft）より左は見え、境の幅 soft の間は右へ薄くなる。
void Revealed(const HIKARI::Texture& image, const HudDraw::Box& box, float edge, float soft, const HIKARI::Color& tint,
              float alpha) {
    const float full = std::clamp(edge - soft, 0.0f, 1.0f);
    Slice(image, box, 0.0f, full, tint, alpha);
    if (full >= 1.0f)
        return;
    const float step = soft / static_cast<float>(kEdgeStrips);
    for (int k = 0; k < kEdgeStrips; ++k) {
        const float u0 = std::max(full, edge - soft + step * static_cast<float>(k));
        const float u1 = std::min(1.0f, edge - soft + step * static_cast<float>(k + 1));
        if (!(u1 > u0))
            continue;
        const float middle = 0.5f * (u0 + u1);
        Slice(image, box, u0, u1, tint, alpha * std::clamp((edge - middle) / soft, 0.0f, 1.0f));
    }
}

HudDraw::Box Centered(float centerX, float centerY, float width, float height) {
    return {centerX - width * 0.5f, centerY - height * 0.5f, width, height};
}

void Step(BossNameCard& card, const HudInput& input) {
    if (input.bossNameShown) {
        if (!card.active || card.hiding) {
            // 消えていく途中でもう一度出す時（巻き戻し）は、初めから現れ直す。
            card.seconds = 0.0f;
            card.hideClock = 0.0f;
            card.stage = input.bossNameStage;
        }
        card.active = true;
        card.hiding = false;
        card.seconds += input.dt;
        return;
    }
    if (!card.active)
        return;
    card.hiding = true;
    card.seconds += input.dt;
    card.hideClock += input.dt;
    if (card.hideClock >= std::max(0.05f, card.hideSeconds)) {
        card.active = false;
        card.hiding = false;
    }
}

} // namespace

bool Draw(BossNameCard& card, const HudInput& input) {
    Step(card, input);
    // 第二形態の名前は、絵が入っていればそちらを出す（消えていく間も、出始めに決めた名前のまま）。
    const bool second = card.stage == 2 && card.secondNameImage.IsSet();
    const HIKARI::Texture& nameImage = second ? card.secondNameImage : card.nameImage;
    const HIKARI::Texture& subImage = second ? card.secondSubImage : card.subImage;
    const float subWidth = second ? card.secondSubWidth : card.subWidth;
    if (!card.active || !nameImage.IsSet())
        return card.active;
    const float t = card.seconds;
    const float out = card.hiding ? HudDraw::Ease(HudDraw::Progress(card.hideClock, 0.0f, card.hideSeconds)) : 0.0f;
    const float alpha = 1.0f - out;
    const float lift = -card.hideRise * out;
    // 現れながら startScale から 1 へ縮み、出ている間はゆっくり driftScale だけ大きくなる。
    const float reveal = HudDraw::Progress(t, 0.0f, card.revealSeconds);
    const float scale = (card.startScale + (1.0f - card.startScale) * HudDraw::EaseOut(reveal)) *
                        (1.0f + card.driftScale * HudDraw::Ease(HudDraw::Progress(t, 0.0f, card.driftSeconds)));

    const float soft = std::max(0.01f, card.revealSoftness);
    const float edge = HudDraw::EaseOut(reveal) * (1.0f + soft);
    const HudDraw::Box name =
        HudDraw::Scaled(Centered(card.centerX, card.nameCenterY + lift, card.nameWidth, card.nameHeight), scale,
                        card.centerX, card.nameCenterY + lift);
    Revealed(nameImage, name, edge, soft, card.tint, alpha * HudDraw::Ease(reveal * 1.6f));

    if (subImage.IsSet()) {
        const float sub = HudDraw::Progress(t, card.subDelay, card.subSeconds);
        const float rise = card.subRise * (1.0f - HudDraw::EaseOut(sub));
        const HudDraw::Box box =
            HudDraw::Scaled(Centered(card.centerX, card.subCenterY + rise + lift, subWidth, card.subHeight), scale,
                            card.centerX, card.nameCenterY + lift);
        Slice(subImage, box, 0.0f, 1.0f, card.tint, alpha * std::clamp(card.subAlpha, 0.0f, 1.0f) * HudDraw::Ease(sub));
    }
    return true;
}

} // namespace Project_TD2_2::BossNameCardDraw
