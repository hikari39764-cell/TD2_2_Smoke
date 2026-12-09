#pragma once

#include <string>
#include <vector>

#include "HIKARI/Game.h"
#include "RankingStore.h"

namespace Project_TD2_2 {

struct SpriteFont;

// ランキングの表と名前の入力の見た目（文・配置・色）。表は、勝った後のやり直しの選び（RetryMenu）とタイトル画面
// （TitleScreen）が、同じ物体のこの部品とスプライトフォントで描く。名前の入力は勝った後だけ。
struct RankingBoard : HIKARI::Component {
    HIKARI_COMPONENT(RankingBoard, "ランキングの表")
    NOTE("同じ物体の「スプライトフォント」で描きます。文を変えて新しい字が要る時は、その字の絵（戦場は "
         "Tools/SpriteFont/HudFont.chars.txt、タイトルは TitleFont.chars.txt）を作り直してください。"
         "画面は 1920 × 1080 の論理ピクセルで置きます。記録はこの PC の保存の枠 ranking に上位 10 件まで残ります。")
    FIELD(std::string, headingText, "ランキング", "表の見出し", HIKARI::Group("文"))
    FIELD(std::string, emptyText, "記録なし", "記録が 1 件も無い時に出す文")
    FIELD(std::string, nameText, "名前", "名前の入力の、入れた名前の前に付ける名前")
    FIELD(std::string, eraseText, "消す", "名前の入力の、1 字消す項目（UI の取り消しの入力でも消える）")
    FIELD(std::string, doneText, "決定", "名前の入力の、名前を決める項目（1 字も無い時は決められない）")

    FIELD(float, headingSize, 48.0f, "表の見出しの字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f),
          HIKARI::Group("表"))
    FIELD(float, textSize, 34.0f, "表の字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, rowGap, 50.0f, "表の行と行の間 (px)", HIKARI::Range(10.0f, 300.0f), HIKARI::Step(1.0f))
    FIELD(float, rankRightX, 720.0f, "順位の右端 (px)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, nameX, 780.0f, "名前の左端 (px)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, timeRightX, 1200.0f, "タイムの右端 (px)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, centerX, 960.0f, "見出しと名前の入力の横の真ん中 (px)", HIKARI::Range(0.0f, 1920.0f),
          HIKARI::Step(1.0f))
    FIELD(float, titleHeadingY, 170.0f, "タイトル：見出しの縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, titleRowTopY, 280.0f, "タイトル：1 位の行の縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, titleBackY, 880.0f, "タイトル：戻るの縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, winHeadingY, 300.0f, "勝った後：見出しの縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, winRowTopY, 370.0f, "勝った後：1 位の行の縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))

    FIELD(float, nameY, 340.0f, "名前の入力：入れた名前の行の縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f), HIKARI::Group("名前の入力"))
    FIELD(float, nameSize, 48.0f, "…入れた名前の字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, slotWidth, 52.0f, "…1 字の枠の幅 (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, labelGap, 40.0f, "…「名前」と枠の間 (px)", HIKARI::Range(0.0f, 300.0f), HIKARI::Step(1.0f))
    FIELD(float, gridTopY, 480.0f, "…字の表の 1 行目の縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, cellWidth, 96.0f, "…字の表の 1 マスの幅 (px)", HIKARI::Range(10.0f, 300.0f), HIKARI::Step(1.0f))
    FIELD(float, cellHeight, 80.0f, "…字の表の 1 マスの高さ (px)", HIKARI::Range(10.0f, 300.0f), HIKARI::Step(1.0f))
    FIELD(float, cellTextSize, 40.0f, "…字の表の字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))

    FIELD(HIKARI::Color, headingColor, (HIKARI::Color{0.961f, 0.933f, 0.863f, 1.0f}), "見出しの色", HIKARI::Group("色"))
    FIELD(HIKARI::Color, textColor, (HIKARI::Color{0.62f, 0.604f, 0.561f, 1.0f}), "表の字・選んでいない字の色")
    FIELD(HIKARI::Color, selectedColor, (HIKARI::Color{0.961f, 0.933f, 0.863f, 1.0f}), "選んでいる字の色")
    FIELD(HIKARI::Color, ownColor, (HIKARI::Color{0.886f, 0.741f, 0.427f, 1.0f}), "今入った記録の行の色")
    FIELD(HIKARI::Color, markColor, (HIKARI::Color{0.788f, 0.655f, 0.486f, 1.0f}),
          "選んでいるマスの下の線・入れる所の線の色")
    FIELD(HIKARI::Color, slotColor, (HIKARI::Color{0.62f, 0.604f, 0.561f, 0.6f}), "名前の枠の下の線の色")
    FIELD(HIKARI::Color, titleShadeColor, (HIKARI::Color{0.02f, 0.02f, 0.025f, 0.96f}),
          "タイトルで表を開いた時に後ろにかける暗さ")
};

// 表を描く。highlight は明るくする行（0 が 1 位、-1 で無し）。alpha は全体の濃さ。
namespace RankingBoardDraw {
void Table(const RankingBoard& board, SpriteFont& font, const std::vector<RankingEntry>& entries, int highlight,
           float headingY, float rowTopY, float alpha);
} // namespace RankingBoardDraw

// 名前の入力：画面の字の表（A〜Z・0〜9・消す・決定）から、上下左右と決定（またはマウス）で 1 字ずつ選ぶ。
namespace NameEntry {
struct State {
    std::string name;
    int column = 0;
    int row = 0;
    bool navigateHeld = true; // 出た時に倒していた向きは数えない。
};
// 1 フレームの操作。決定で名前が決まったら true。
bool Control(const RankingBoard& board, State& state);
void Draw(const RankingBoard& board, SpriteFont& font, const State& state, float alpha);
} // namespace NameEntry

} // namespace Project_TD2_2
