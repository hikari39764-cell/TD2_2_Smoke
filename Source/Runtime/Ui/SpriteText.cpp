#include "SpriteText.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

#include "HIKARI/Game/Ui.h"

namespace Project_TD2_2::SpriteText {
namespace {

// UTF-8 の次の 1 字を読み、text の先を進める。壊れた並びは 1 バイトを飛ばして U+FFFD を返す。
uint32_t NextCodepoint(std::string_view& text) {
    const auto byte = [&](size_t i) { return static_cast<uint8_t>(text[i]); };
    const uint8_t lead = byte(0);
    size_t length = 1;
    uint32_t code = lead;
    if (lead >= 0xF0u) {
        length = 4;
        code = lead & 0x07u;
    } else if (lead >= 0xE0u) {
        length = 3;
        code = lead & 0x0Fu;
    } else if (lead >= 0xC0u) {
        length = 2;
        code = lead & 0x1Fu;
    }
    if (length > text.size()) {
        text.remove_prefix(1);
        return 0xFFFDu;
    }
    for (size_t i = 1; i < length; ++i) {
        if ((byte(i) & 0xC0u) != 0x80u) {
            text.remove_prefix(1);
            return 0xFFFDu;
        }
        code = (code << 6u) | (byte(i) & 0x3Fu);
    }
    text.remove_prefix(length);
    return code;
}

const std::unordered_map<uint32_t, int>& Lookup(SpriteFont& font) {
    if (!font.lookupBuilt || font.lookupSource != font.glyphs) {
        font.lookup.clear();
        std::string_view rest = font.glyphs;
        int index = 0;
        while (!rest.empty())
            font.lookup.emplace(NextCodepoint(rest), index++);
        font.glyphCount = index;
        font.lookupSource = font.glyphs;
        font.lookupBuilt = true;
    }
    return font.lookup;
}

bool IsNarrow(uint32_t code) { return code < 0x0100u || (code >= 0xFF61u && code <= 0xFF9Fu); }

// 半角の字の幅の表を、narrowWidths（空白で区切った 95 個の数）から作る。
void BuildWidths(SpriteFont& font) {
    if (font.widthsBuilt && font.widthsSource == font.narrowWidths)
        return;
    font.widthsBuilt = true;
    font.widthsSource = font.narrowWidths;
    font.hasWidths = false;
    const char* text = font.narrowWidths.c_str();
    int count = 0;
    while (count < 95) {
        char* end = nullptr;
        const float value = std::strtof(text, &end);
        if (end == text)
            break;
        font.widths[count++] = value;
        text = end;
    }
    font.hasWidths = count == 95;
}

// 半角の英字・記号は、幅の表があればその幅に字の間を足して送る（大文字の O・N・W などが詰まらないよう）。数字と空白は
// いつも narrowAdvance（タイムの数字が変わっても位置が揺れないよう）。
float Advance(SpriteFont& font, uint32_t code, float size) {
    if (!IsNarrow(code))
        return font.wideAdvance * size;
    BuildWidths(font);
    const bool digit = code >= '0' && code <= '9';
    if (font.hasWidths && !digit && code > 0x20u && code <= 0x7Eu) {
        const float width = font.widths[code - 0x20u];
        if (width > 0.0f)
            return (width + font.narrowGap) * size;
    }
    return font.narrowAdvance * size;
}

// マスの番号 cell を、(x, y) から width × height に描く。inset はマスの縁から内へ寄せる割合（白いマスの端のにじみ除け）。
void DrawCell(const SpriteFont& font, int cell, float x, float y, float width, float height, HIKARI::Color color,
              float inset) {
    if (!font.atlas.IsSet() || font.columns <= 0 || cell < 0)
        return;
    // 字の後ろに、白い四角と縁の透ける楕円の 2 マスがある。
    const int count = font.glyphCount + 2;
    const int rows = (count + font.columns - 1) / font.columns;
    const float cellU = 1.0f / static_cast<float>(font.columns);
    const float cellV = 1.0f / static_cast<float>(std::max(rows, 1));
    const float column = static_cast<float>(cell % font.columns);
    const float row = static_cast<float>(cell / font.columns);
    HIKARI::Ui::ImageStyle style{};
    style.tint = color;
    style.u0 = (column + inset) * cellU;
    style.u1 = (column + 1.0f - inset) * cellU;
    style.v0 = (row + inset) * cellV;
    style.v1 = (row + 1.0f - inset) * cellV;
    (void)HIKARI::Ui::Image(font.atlas, x, y, width, height, style);
}

// 字のマスを縁から内へ寄せて切り出す割合（64 px のマスで約 4 px。字はマスの真ん中の 78% なので欠けない）。寄せないと、
// 縮めて描く時に隣のマスの縁がにじんで線になる（最後の字の隣は白い四角のマスなので、その字の右に縦の線が出た）。
constexpr float kGlyphInset = 0.06f;

// 字を並べる。draw が false なら量るだけ。
float Run(SpriteFont& font, std::string_view text, float x, float y, float size, HIKARI::Color color, bool draw) {
    const auto& lookup = Lookup(font);
    const float cell = size / std::max(font.emShare, 0.01f);
    // マスの中の字は、マスの真ん中に置いてある（ツールの並べ方）。
    const float centerY = y + 0.5f * size;
    float pen = 0.0f;
    std::string_view rest = text;
    while (!rest.empty()) {
        const uint32_t code = NextCodepoint(rest);
        const float advance = Advance(font, code, size);
        if (draw && code != 0x20u) {
            const auto found = lookup.find(code);
            if (found != lookup.end()) {
                const float centerX = x + pen + 0.5f * advance;
                const float inner = cell * (1.0f - 2.0f * kGlyphInset);
                DrawCell(font, found->second, centerX - 0.5f * inner, centerY - 0.5f * inner, inner, inner, color,
                         kGlyphInset);
            }
        }
        pen += advance;
    }
    return pen;
}

// [ ] で区切り、札の中身と外の文を順に渡す。
template <class Callback>
void ForEachPart(std::string_view text, Callback&& callback) {
    while (!text.empty()) {
        const size_t open = text.find('[');
        const size_t close = open == std::string_view::npos ? open : text.find(']', open + 1);
        if (open == std::string_view::npos || close == std::string_view::npos) {
            callback(text, false);
            return;
        }
        if (open > 0)
            callback(text.substr(0, open), false);
        callback(text.substr(open + 1, close - open - 1), true);
        text.remove_prefix(close + 1);
    }
}

float CapWidth(SpriteFont& font, std::string_view label, float size, const CapStyle& cap) {
    const float inner = Run(font, label, 0.0f, 0.0f, size * cap.textShare, {}, false);
    return cap.boxed ? inner + 2.0f * cap.paddingShare * size : inner;
}

} // namespace

float Draw(SpriteFont& font, std::string_view text, float x, float y, float size, HIKARI::Color color) {
    return Run(font, text, x, y, size, color, true);
}

float Measure(SpriteFont& font, std::string_view text, float size) {
    return Run(font, text, 0.0f, 0.0f, size, {}, false);
}

float DrawRich(SpriteFont& font, std::string_view text, float x, float y, float size, HIKARI::Color color,
               const CapStyle& cap) {
    float pen = 0.0f;
    ForEachPart(text, [&](std::string_view part, bool isCap) {
        if (!isCap) {
            pen += Run(font, part, x + pen, y, size, color, true);
            return;
        }
        const float gap = cap.gapShare * size;
        const float width = CapWidth(font, part, size, cap);
        const float height = cap.heightShare * size;
        const float left = x + pen + gap;
        const float top = y + 0.5f * (size - height);
        if (cap.boxed) {
            Box(font, left, top, width, height, cap.fill);
            Frame(font, left, top, width, height, cap.border, cap.edge);
        }
        const float textSize = size * cap.textShare;
        Run(font, part, left + (cap.boxed ? cap.paddingShare * size : 0.0f), y + 0.5f * (size - textSize), textSize,
            cap.text, true);
        pen += width + 2.0f * gap;
    });
    return pen;
}

float MeasureRich(SpriteFont& font, std::string_view text, float size, const CapStyle& cap) {
    float pen = 0.0f;
    ForEachPart(text, [&](std::string_view part, bool isCap) {
        pen += isCap ? CapWidth(font, part, size, cap) + 2.0f * cap.gapShare * size : Measure(font, part, size);
    });
    return pen;
}

void Box(SpriteFont& font, float x, float y, float width, float height, HIKARI::Color color) {
    if (width <= 0.0f || height <= 0.0f)
        return;
    (void)Lookup(font);
    const int solid = font.glyphCount;
    DrawCell(font, solid, x, y, width, height, color, 0.25f);
}

void Soft(SpriteFont& font, float x, float y, float width, float height, HIKARI::Color color) {
    if (width <= 0.0f || height <= 0.0f)
        return;
    (void)Lookup(font);
    // 縁は透けているので、隣のマス（白い四角）がにじまないよう少し内から切り出す。
    DrawCell(font, font.glyphCount + 1, x, y, width, height, color, 0.05f);
}

void Frame(SpriteFont& font, float x, float y, float width, float height, float border, HIKARI::Color color) {
    const float b = std::min({border, 0.5f * width, 0.5f * height});
    Box(font, x, y, width, b, color);
    Box(font, x, y + height - b, width, b, color);
    Box(font, x, y + b, b, height - 2.0f * b, color);
    Box(font, x + width - b, y + b, b, height - 2.0f * b, color);
}

} // namespace Project_TD2_2::SpriteText
