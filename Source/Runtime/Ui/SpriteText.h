#pragma once

#include <string_view>

#include "HIKARI/Game.h"
#include "SpriteFont.h"

namespace Project_TD2_2::SpriteText {

// ボタンの札（[ ] で囲んだ所）の見た目。大きさは字の大きさに対する割合。boxed が false なら札（地と縁）を描かず、
// 字の色だけを text にする（余白は使わない）。
struct CapStyle {
    bool boxed = true;
    float textShare = 0.8f;    // 札の中の字の大きさ
    float paddingShare = 0.3f; // 札の左右の余白
    float heightShare = 1.25f; // 札の高さ
    float gapShare = 0.12f;    // 札の外の左右の空き
    float border = 2.0f;       // 縁の太さ (px)
    HIKARI::Color fill{0.12f, 0.13f, 0.16f, 0.95f};
    HIKARI::Color edge{0.85f, 0.87f, 0.9f, 1.0f};
    HIKARI::Color text{1.0f, 1.0f, 1.0f, 1.0f};
};

// 文字の行の左上 (x, y) から、字の大きさ size (px) で描く。描いた幅 (px) を返す。改行はしない。
float Draw(SpriteFont& font, std::string_view text, float x, float y, float size, HIKARI::Color color);
float Measure(SpriteFont& font, std::string_view text, float size);

// [ ] で囲んだ所をボタンの札にして（boxed でなければ色だけ変えて）描く（[WASD] など）。描いた幅を返す。
float DrawRich(SpriteFont& font, std::string_view text, float x, float y, float size, HIKARI::Color color,
               const CapStyle& cap);
float MeasureRich(SpriteFont& font, std::string_view text, float size, const CapStyle& cap);

// 塗りつぶしの四角（絵の白いマスを使う）。
void Box(SpriteFont& font, float x, float y, float width, float height, HIKARI::Color color);
// 真ん中が濃く縁へ向かって透ける楕円（絵の楕円のマスを使う）。文の後ろの影に使う。
void Soft(SpriteFont& font, float x, float y, float width, float height, HIKARI::Color color);
// 縁だけの四角。
void Frame(SpriteFont& font, float x, float y, float width, float height, float border, HIKARI::Color color);

} // namespace Project_TD2_2::SpriteText
