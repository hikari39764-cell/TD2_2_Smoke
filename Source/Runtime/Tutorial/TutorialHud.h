#pragma once

#include <string>

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// チュートリアルの画面の文。同じ物体の TutorialFlow の課題を、同じ物体の SpriteFont（明朝体）で、画面下の中央に
// 文だけで描く（板・帯・札は出さない。読みやすさのため、文の後ろに縁のぼけた薄い影を敷く）。文の中の [ ] で囲んだ
// 所はボタンの名前で、色を控えめにする。
struct TutorialHud : HIKARI::Component {
    HIKARI_COMPONENT(TutorialHud, "チュートリアルの画面")
    NOTE("同じ物体の「チュートリアルの流れ」と「スプライトフォント」を使います。文の [ ] で囲んだ所はボタンの名前で、"
         "「ボタンの名前の色」で描きます。文に新しい字を使う時は、スプライトフォントの png を作り直してください"
         "（字が無いと描かれません）。")
    FIELD(std::string, walkGoal, "[左スティック／WASD]　移動", "課題 1：歩く", HIKARI::Group("文"))
    FIELD(std::string, lookGoal, "[右スティック／マウス]　視点", "課題 1：見回す")
    FIELD(std::string, lockGoal, "[R3／Tab]　ロックオン", "課題 2：ロックオン")
    FIELD(std::string, shotGoal, "[RT／左クリック]　煙を放つ", "課題 3：撃つ（後ろに「1/3」の数が付く）")
    FIELD(std::string, absorbGoal, "[LT／右クリック　長押し]　煙を吸う", "課題 4：土の煙を吸う")
    FIELD(std::string, dodgeGoal, "[B／Space]　斬撃を回避", "課題 5：斬撃を回避（後ろに数が付く）")
    FIELD(std::string, swallowGoal, "[LT／右クリック　長押し]　斬撃を吸う", "課題 6：斬撃を吸う（後ろに数が付く）")
    FIELD(std::string, healGoal, "[X／R]　回復", "課題 7：回復")
    FIELD(std::string, doneText, "門が開いた", "全部終わった時の文")

    FIELD(float, centerX, 960.0f, "文の真ん中の横の位置 (px。画面は 1920 × 1080)", HIKARI::Range(0.0f, 1920.0f),
          HIKARI::Step(1.0f), HIKARI::Group("置き方"))
    FIELD(float, bottomY, 1036.0f, "一番下の行の下端 (px)", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, textSize, 32.0f, "字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, lineGap, 14.0f, "行の間 (px)", HIKARI::Range(0.0f, 100.0f), HIKARI::Step(1.0f))
    FIELD(float, backWidthScale, 1.8f, "文の後ろの影の幅（一番長い行の幅に対する倍率、0 で影なし）",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.05f))
    FIELD(float, backHeightScale, 2.6f, "文の後ろの影の高さ（行の高さの合計に対する倍率）", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, shadowOffset, 2.0f, "影のずれ (px、0 で影なし)", HIKARI::Range(0.0f, 20.0f), HIKARI::Step(0.5f))

    FIELD(float, fadeInSeconds, 0.6f, "課題の文が現れる時間 (秒)", HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f),
          HIKARI::Group("間"))
    FIELD(float, doneDim, 0.35f, "できた行の濃さ（1 で変えない、0 で消す）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.05f))
    FIELD(float, doneSeconds, 4.0f, "全部終わった時の文を出しておく時間 (秒)", HIKARI::Range(0.0f, 60.0f),
          HIKARI::Step(0.1f))
    FIELD(float, fadeOutSeconds, 1.0f, "全部終わった時の文が消えていく時間 (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.1f))

    FIELD(HIKARI::Color, textColor, (HIKARI::Color{0.96f, 0.95f, 0.92f, 1.0f}), "文の色", HIKARI::Group("色"))
    FIELD(HIKARI::Color, keyColor, (HIKARI::Color{0.78f, 0.77f, 0.74f, 1.0f}), "ボタンの名前と数の色")
    FIELD(HIKARI::Color, shadowColor, (HIKARI::Color{0.0f, 0.0f, 0.0f, 0.55f}), "字の影の色")
    FIELD(HIKARI::Color, backColor, (HIKARI::Color{0.0f, 0.0f, 0.0f, 0.6f}), "文の後ろの影の色（真ん中の濃さ）")
};

} // namespace Project_TD2_2
