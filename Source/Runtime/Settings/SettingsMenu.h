#pragma once

#include <string>

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 保存する設定。保存の枠は "settings"。
struct SettingsData {
    HIKARI_DATA(SettingsData)
    FIELD(bool, fullscreen, false, "全画面")
    FIELD(bool, performance, false, "速度優先（false は画質優先）")
    FIELD(int, volume, 8, "音量（0〜10）", HIKARI::Range(0, 10))
    FIELD(bool, showClock, false, "戦闘時間を表示（ボス戦の間、右上にタイムを出す）")
};

// 設定画面（画面モード・描画・音量・戦闘時間を表示）。同じ物体の「スプライトフォント」で描く。タイトルではタイトル画面の
// 「設定」から、戦場ではメニューの入力（P / Start）で開き、開いている間はゲームを止め、戦いの入力を切る。値は閉じた時に
// 保存する。戦場では、戦闘時間を表示が ON の時、ボス戦の間（演出の間と決着の後を除く）右上に戦いの時計（Fight.Seconds）を出す。
struct SettingsMenu : HIKARI::Component {
    HIKARI_COMPONENT(SettingsMenu, "設定画面")
    NOTE("同じ物体の「スプライトフォント」で描きます。文を変えて新しい字が要る時は、その字の絵を作り直してください。"
         "画面は 1920 × 1080 の論理ピクセルで置きます。")
    FIELD(std::string, titleText, "設定", "見出し", HIKARI::Group("文"))
    FIELD(std::string, screenText, "画面", "画面の項目の名前")
    FIELD(std::string, fullscreenText, "全画面", "…全画面の時の値")
    FIELD(std::string, windowText, "ウィンドウ", "…ウィンドウの時の値")
    FIELD(std::string, graphicsText, "描画", "描画の項目の名前")
    FIELD(std::string, qualityText, "画質優先", "…画質優先の時の値")
    FIELD(std::string, performanceText, "速度優先", "…速度優先の時の値")
    FIELD(std::string, volumeText, "音量", "音量の項目の名前")
    FIELD(std::string, clockText, "戦闘時間を表示", "戦闘時間を表示の項目の名前")
    FIELD(std::string, clockOnText, "ON", "…出す時の値")
    FIELD(std::string, clockOffText, "OFF", "…出さない時の値")
    FIELD(std::string, backText, "戻る", "閉じる項目の名前")

    FIELD(float, headingSize, 56.0f, "見出しの字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f),
          HIKARI::Group("配置"))
    FIELD(float, textSize, 38.0f, "項目の字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, headingY, 270.0f, "見出しの縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, rowTopY, 420.0f, "一つ目の項目の縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, rowGap, 96.0f, "項目と項目の間 (px)", HIKARI::Range(0.0f, 500.0f), HIKARI::Step(1.0f))
    FIELD(float, labelX, 560.0f, "項目の名前の左端 (px)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, valueX, 1240.0f, "値の横の真ん中 (px)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, arrowGap, 170.0f, "値の真ん中から左右の < > までの間 (px)", HIKARI::Range(0.0f, 600.0f),
          HIKARI::Step(1.0f))

    FIELD(HIKARI::Color, shadeColor, (HIKARI::Color{0.02f, 0.02f, 0.025f, 0.82f}), "戦場で後ろにかける暗さ",
          HIKARI::Group("色"))
    FIELD(HIKARI::Color, titleShadeColor, (HIKARI::Color{0.02f, 0.02f, 0.025f, 0.96f}), "タイトルで後ろにかける暗さ")
    FIELD(HIKARI::Color, textColor, (HIKARI::Color{0.62f, 0.604f, 0.561f, 1.0f}), "選んでいない字の色")
    FIELD(HIKARI::Color, selectedColor, (HIKARI::Color{0.961f, 0.933f, 0.863f, 1.0f}), "選んでいる字と見出しの色")
    FIELD(HIKARI::Color, markColor, (HIKARI::Color{0.788f, 0.655f, 0.486f, 1.0f}), "選んでいる印（左の縦の棒）の色")

    FIELD(float, clockRight, 1872.0f, "右上のタイムの右端 (px)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f),
          HIKARI::Group("戦闘時間"))
    FIELD(float, clockTop, 36.0f, "右上のタイムの上端 (px)", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, clockSize, 40.0f, "右上のタイムの字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(HIKARI::Color, clockColor, (HIKARI::Color{0.961f, 0.933f, 0.863f, 0.9f}), "右上のタイムの色")

    void OnStart() override;
    void OnDestroy() override;

    // 動いている間の状態（保存しない）。openRequested はタイトル画面が立てる。
    bool openRequested = false;
    bool open = false;
    // 開いた後、取り消し（P / Start も含む）を一度離したか。離すまでは閉じない（開くのに押したままの入力で閉じない）。
    bool closeArmed = false;
    // 戦場で閉じた後、閉じるのに押した入力を離すまで、ゲームを止めたまま戦いの入力を戻さずに待っている。
    bool releasing = false;
    bool onTitle = false;
    int selected = 0;
    bool navigateHeld = false;
    // 前のフレームのマウスの位置（論理ピクセル）。マウスが動いた時だけ、重ねた項目を選ぶ。
    bool pointerKnown = false;
    float pointerX = 0.0f;
    float pointerY = 0.0f;
    SettingsData data;
};

namespace SettingsMenuSystem {
// 毎フレーム、ほかの画面の字より後に呼ぶ：開く・操作・描く・閉じる。
void LateUpdate();
} // namespace SettingsMenuSystem

} // namespace Project_TD2_2
