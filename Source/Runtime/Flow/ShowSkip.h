#pragma once

#include <cstdint>
#include <string>

#include "HIKARI/Game.h"
#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/FrameContext.h"

namespace Project_TD2_2 {

// 演出を飛ばす入力。どの演出も同じ（キーボードは Space、パッドは A）で、押し続けて飛ばす。
inline constexpr const char* kShowSkipAction = "Gameplay.Jump";

// 飛ばす長押しを数えている演出（演出が替わったら、数え直す）。
// FinalRoar は、第 3 段階の入りを一度飛ばした後に流し直す、咆哮の吹き飛ばしとひょうたんの目覚め。
enum class SkipShow : uint8_t { Opening, Intro, Shift, Final, FinalRoar, Ending };

// 演出を飛ばす長押しと、押している間に画面の右下へ出す札（文と、満ちていく条）。同じ物体の SpriteFont で字を描く。
// 飛ばせる演出は、飛ばせる間に毎フレーム ShowSkipRules::Ask を呼ぶ。演出が始まる前から押していた入力は、一度離すまで
// 数えない（Final を飛ばして FinalRoar へ移った時だけは、押し続けていれば、そのまま次の分を数える）。短く押しただけなら飛ばず、札が出て、離すと条が空へ戻る。
struct ShowSkip : HIKARI::Component {
    HIKARI_COMPONENT(ShowSkip, "演出を飛ばす")
    NOTE("どの演出（開幕・登場・変わり目・第三段階の入り・締め）も、跳ぶ入力（Space／A）の長押しで飛ばします。"
         "同じ物体の「スプライトフォント」で札の文を描きます。文に新しい字を使う時は、スプライトフォントの png を"
         "作り直してください（字が無いと描かれません）。画面は 1920 × 1080 の論理ピクセルで置きます。")

    FIELD(float, holdSeconds, 1.0f, "飛ばすのに押し続ける秒", HIKARI::Range(0.1f, 5.0f), HIKARI::Step(0.05f),
          HIKARI::Group("長押し"))
    FIELD(float, drainSeconds, 0.3f, "途中で離した時、満ちきった条が空へ戻る秒", HIKARI::Range(0.01f, 5.0f),
          HIKARI::Step(0.05f))
    FIELD(std::string, label, "[A／Space]　長押しでスキップ", "札の文（[ ] で囲んだ所はボタンの名前）",
          HIKARI::Group("札"))
    FIELD(float, lingerSeconds, 1.5f, "離した後も札を出しておく秒", HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, right, 1856.0f, "札の右端 (px。画面は 1920 × 1080)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, bottom, 910.0f, "札の下端（条の下端）(px)", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f),
          HIKARI::Tip(
              "演出の上下の黒帯（横縦比 2.39）は、この画面の y 942 より下を覆います。それより上に置いてください。"))
    FIELD(HIKARI::Color, textColor, (HIKARI::Color{0.96f, 0.95f, 0.92f, 1.0f}), "文の色", HIKARI::Group("色"))
    FIELD(HIKARI::Color, keyColor, (HIKARI::Color{0.78f, 0.77f, 0.74f, 1.0f}), "ボタンの名前の色")
    FIELD(HIKARI::Color, barBackColor, (HIKARI::Color{1.0f, 1.0f, 1.0f, 0.2f}), "条の空の所の色")
    FIELD(HIKARI::Color, barFillColor, (HIKARI::Color{0.96f, 0.95f, 0.92f, 0.95f}), "条の満ちた所の色")

    static constexpr float textSize = 26.0f;      // 字の大きさ (px)
    static constexpr float barGap = 8.0f;         // 字と条の間 (px)
    static constexpr float barHeight = 3.0f;      // 条の太さ (px)
    static constexpr float shadowOffset = 2.0f;   // 字の影のずれ (px)
    static constexpr float fadeInSeconds = 0.15f; // 札が現れきる秒
    static constexpr float fadeOutSeconds = 0.4f; // 札が消えきる秒

    // 動いている間の状態（保存しない）。
    // 最後に数えたフレームと演出（続けて頼まれている間は、同じ長押しを数え続ける）。
    uint64_t askedFrame = 0;
    SkipShow askedShow = SkipShow::Opening;
    bool asked = false;
    // 描く側が、前に描いてから頼まれたかを知る印（描くたびに下ろす）。
    bool askedSinceDraw = false;
    // 一度離したか（演出の前から押していた入力を数えない）、押し続けた秒、飛ばしたか、押したことがあるか、
    // 最後に押していた時からの秒。
    bool armed = false;
    float held = 0.0f;
    bool done = false;
    bool touched = false;
    float sinceHeld = 1000.0f;
    // 飛ばした後、その長押しを離すまで（跳ぶ入力を、ほかの使い道へ渡さない間）。
    bool swallowing = false;
    // 札の濃さ（0〜1）。
    float alpha = 0.0f;
};

namespace ShowSkipRules {
// 飛ばせる演出が、飛ばせる間に毎フレーム呼ぶ。押し続けて満ちたフレームに 1 度だけ true を返す。場面に ShowSkip が
// 無ければ、いつも false（飛ばせない）。
bool Ask(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, SkipShow show);
// 演出を飛ばした長押しを、まだ離していないか（その間、跳ぶ入力を筋斗雲の上昇などに使わない）。
bool Swallowing();
} // namespace ShowSkipRules

namespace ShowSkipSystem {
// 毎フレーム、ほかの画面の字の後に呼ぶ：札を描き、飛ばした長押しが離れたかを見る。
void LateUpdate();
} // namespace ShowSkipSystem

} // namespace Project_TD2_2
