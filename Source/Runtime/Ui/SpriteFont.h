#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// スプライトフォント。字を並べた png（atlas）と、その並び順（glyphs）で、画面に文字を描く（SpriteText が読む）。
// png と並び順は Tools/SpriteFont/MakeSpriteFont.ps1 で作る。並びの最後の字の次のマスは白い四角、その次は縁へ透ける
// 白い楕円（四角や文の後ろの影に使う）。
struct SpriteFont : HIKARI::Component {
    HIKARI_COMPONENT(SpriteFont, "スプライトフォント")
    NOTE("Tools/SpriteFont/MakeSpriteFont.ps1 で作った png と字の並びで文字を描きます。文を変えて新しい字が要る時は、"
         "Tools/SpriteFont/TutorialFont.chars.txt に字を足してツールを流し直し、出た .glyphs.txt の中身を「字の並び」に"
         "貼ってください。並びに無い字は描かれません（幅だけ空きます）。")
    FIELD(HIKARI::Texture, atlas, {}, "文字の絵（png）", HIKARI::Group("文字の絵"))
    FIELD(std::string, glyphs, {}, "字の並び（ツールが出す .glyphs.txt の中身。png のマスと同じ順）")
    FIELD(int, columns, 32, "絵の横のマスの数（ツールの Columns と同じ）", HIKARI::Range(1, 256))
    FIELD(int, cellPixels, 64, "1 マスの画素（ツールの Cell と同じ）", HIKARI::Range(8, 1024))
    FIELD(float, emShare, 0.78f, "マスに対する字の大きさの割合（ツールの EmScale と同じ）", HIKARI::Range(0.1f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(float, wideAdvance, 1.04f, "全角の字の送り（字の大きさに対する割合）", HIKARI::Range(0.1f, 3.0f),
          HIKARI::Step(0.01f), HIKARI::Group("並べ方"))
    FIELD(float, narrowAdvance, 0.56f, "半角の字の送り（字の大きさに対する割合。数字と空白、幅の無い時は全部の半角）",
          HIKARI::Range(0.1f, 3.0f), HIKARI::Step(0.01f))
    FIELD(std::string, narrowWidths, {},
          "半角の字の幅（ツールが出す .widths.txt の中身。空白〜~ の 95 個）。あれば英字・記号はこの幅で並べる")
    FIELD(float, narrowGap, 0.06f, "幅で並べる半角の字と字の間（字の大きさに対する割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))

    // 字（Unicode の番号）からマスの番号を引く表。glyphs が変わると作り直す（SpriteText が持つ）。
    std::unordered_map<uint32_t, int> lookup;
    std::string lookupSource;
    bool lookupBuilt = false;
    // 並びの字の数（この次のマスが白い四角、その次が楕円）。
    int glyphCount = 0;
    // narrowWidths を読んだ表（空白〜~。0 は幅が無い）。narrowWidths が変わると作り直す。
    float widths[95]{};
    std::string widthsSource;
    bool widthsBuilt = false;
    bool hasWidths = false;
};

} // namespace Project_TD2_2
