#include "HudDraw.h"

#include <algorithm>
#include <cmath>

namespace Project_TD2_2::HudDraw {

void Image(const HIKARI::Texture& image, const Box& box, float u0, float u1, float alpha, const HIKARI::Ui::Rect& clip,
           float brightness) {
    if (!image.IsSet() || !(alpha > 0.002f) || !(u1 > u0) || !(box.width > 0.0f) || !(box.height > 0.0f))
        return;
    HIKARI::Ui::ImageStyle style{};
    const float bright = std::isfinite(brightness) ? std::clamp(brightness, 0.0f, 4.0f) : 1.0f;
    style.tint = {bright, bright, bright, std::min(alpha, 1.0f)};
    style.u0 = u0;
    style.u1 = u1;
    style.clip = clip;
    (void)HIKARI::Ui::Image(image, box.x, box.y, box.width, box.height, style);
}

void UpTo(const HIKARI::Texture& image, const Box& box, float u, float alpha, const HIKARI::Ui::Rect& clip,
          float brightness) {
    const float end = std::clamp(u, 0.0f, 1.0f);
    Image(image, {box.x, box.y, box.width * end, box.height}, 0.0f, end, alpha, clip, brightness);
}

Box Scaled(const Box& box, float scale, float centerX, float centerY) {
    return {centerX + (box.x - centerX) * scale, centerY + (box.y - centerY) * scale, box.width * scale,
            box.height * scale};
}

Box ScaledY(const Box& box, float scale, float centerY) {
    return {box.x, centerY + (box.y - centerY) * scale, box.width, box.height * scale};
}

Box Moved(const Box& box, float dx, float dy) { return {box.x + dx, box.y + dy, box.width, box.height}; }

float Ratio(float value, float maximum) { return maximum > 0.0f ? std::clamp(value / maximum, 0.0f, 1.0f) : 0.0f; }

float Ease(float k) {
    const float t = std::clamp(k, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float EaseOut(float k) {
    const float t = 1.0f - std::clamp(k, 0.0f, 1.0f);
    return 1.0f - t * t * t;
}

float Progress(float time, float start, float seconds) {
    if (!(seconds > 0.0f))
        return time >= start ? 1.0f : 0.0f;
    return std::clamp((time - start) / seconds, 0.0f, 1.0f);
}

float MoveToward(float value, float target, float step) {
    if (value < target)
        return std::min(target, value + step);
    return std::max(target, value - step);
}

float Flicker(float time, float seed) {
    // 周期の合わない 3 つの正弦を重ねる（同じ形が繰り返して見えにくい）。
    const float wave = std::sin(time * 7.3f + seed) * 0.5f + std::sin(time * 12.9f + seed * 2.1f) * 0.3f +
                       std::sin(time * 23.7f + seed * 3.7f) * 0.2f;
    return std::clamp(0.5f + 0.5f * wave, 0.0f, 1.0f);
}

} // namespace Project_TD2_2::HudDraw
