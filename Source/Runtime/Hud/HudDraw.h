#pragma once

#include "HIKARI/Game.h"
#include "HIKARI/Game/Ui.h"

namespace Project_TD2_2::HudDraw {

// 画面（1920 × 1080 の論理ピクセル）の矩形。
struct Box {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

// 絵の横の範囲 [u0, u1] を、box 全体へ引き伸ばして描く。alpha は不透明度（0 以下なら描かない）。brightness は絵の色に
// 掛ける倍率（1 で絵のまま。1 を超えると明るくなり、色ごとに 1 で頭打ち）。
void Image(const HIKARI::Texture& image, const Box& box, float u0, float u1, float alpha,
           const HIKARI::Ui::Rect& clip = {}, float brightness = 1.0f);
// 絵の全体を box に描く。
inline void Whole(const HIKARI::Texture& image, const Box& box, float alpha, const HIKARI::Ui::Rect& clip = {}) {
    Image(image, box, 0.0f, 1.0f, alpha, clip);
}
// 条の中身：絵の左端から u までだけを、box の同じ所に描く（u は box の幅に対する割合）。
void UpTo(const HIKARI::Texture& image, const Box& box, float u, float alpha, const HIKARI::Ui::Rect& clip = {},
          float brightness = 1.0f);

// box を (centerX, centerY) を中心に scale 倍した矩形。縦だけを変える時は ScaledY。
Box Scaled(const Box& box, float scale, float centerX, float centerY);
Box ScaledY(const Box& box, float scale, float centerY);
Box Moved(const Box& box, float dx, float dy);

// value ÷ maximum を 0〜1 へ切った割合。maximum が 0 以下なら 0。
float Ratio(float value, float maximum);
// k を 0〜1 へ切った、なめらかな出入り（smoothstep）と、出だしの速い減速（1 − (1 − k)^3）。
float Ease(float k);
float EaseOut(float k);
// 時刻 time が start から seconds かけて 0→1 になる割合（seconds が 0 以下なら、start を過ぎたら 1）。
float Progress(float time, float start, float seconds);
// value を target へ、最大 step だけ寄せる。
float MoveToward(float value, float target, float step);
// 1 秒あたりの揺らぎ（0〜1）。火の粉・火の光のちらつきに使う。seed で揺らぎの位相を変える。
float Flicker(float time, float seed);

} // namespace Project_TD2_2::HudDraw
