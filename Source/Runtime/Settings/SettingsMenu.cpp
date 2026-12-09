#include "SettingsMenu.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Game/Ui.h"
#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/DisplaySettingsView.h"
#include "../Common/GameLog.h"
#include "../Flow/BattleClock.h"
#include "../Flow/FlowComponent.h"
#include "../Flow/FlowCutscene.h"
#include "../Flow/RetryMenu.h"
#include "../Title/TitleScreen.h"
#include "../Ui/SpriteFont.h"
#include "../Ui/SpriteText.h"
#include "../Ui/UiSounds.h"

namespace Project_TD2_2 {
namespace {

constexpr float kScreenWidth = 1920.0f;
constexpr float kScreenHeight = 1080.0f;
constexpr std::string_view kSlot = "settings";
constexpr std::string_view kUiContext = "UI";
constexpr std::string_view kGameplayContext = "Gameplay";
constexpr float kNavigatePress = 0.5f;
constexpr float kNavigateRelease = 0.3f;
constexpr int kScreenRow = 0;
constexpr int kGraphicsRow = 1;
constexpr int kVolumeRow = 2;
constexpr int kClockRow = 3;
constexpr int kBackRow = 4;
constexpr int kRowCount = 5;
constexpr int kVolumeSteps = 10;

void ApplyVolume(const SettingsData& data) {
    HIKARI::Audio::SetBusVolume("Master", static_cast<float>(std::clamp(data.volume, 0, kVolumeSteps)) /
                                              static_cast<float>(kVolumeSteps));
}

// 描画の 2 つのモードが変えるのは、アンチエイリアスと内部で描く解像度だけ（出力は 1080p のまま）。影・雲・煙などの
// 質はプロジェクト共通の設定（render_quality.json）で、ゲームの実行中には変えられない。
//   画質優先：DLSS Quality（内部は約 720p）。DLSS が使えない GPU では 1080p の TAA。
//   速度優先：DLSS Performance（内部は 540p）。DLSS が使えない GPU では 720p の TAA。
void SetGraphics(const HIKARI::DisplaySettingsView& display, bool performance,
                 HIKARI::GameProjectDisplaySettings& settings) {
    HIKARI::GameProjectDisplayCapabilities capabilities{};
    const bool dlss = display.GetCapabilities(capabilities) &&
                      capabilities.Supports(HIKARI::GameProjectAntiAliasing::DLSS);
    settings.antiAliasing = dlss ? HIKARI::GameProjectAntiAliasing::DLSS : HIKARI::GameProjectAntiAliasing::TAA;
    settings.dlssQuality =
        performance ? HIKARI::GameProjectDlssQuality::Performance : HIKARI::GameProjectDlssQuality::Quality;
    settings.renderResolution = !dlss && performance ? HIKARI::GameProjectDisplayResolution::P720
                                                     : HIKARI::GameProjectDisplayResolution::P1080;
}

// 画面と描画の設定を 1 回でまとめて頼む（別々に頼むと、後の方が前の分を元の値で上書きする）。全画面は枠なしの
// 全画面。ゲームの窓でない所（無頭の実行など）では変えられないので、記録だけ残す。
void ApplyDisplay(const SettingsData& data) {
    const HIKARI::DisplaySettingsView display = HIKARI::Extend::CurrentWorld().GetDisplaySettings();
    HIKARI::GameProjectDisplaySettings settings{};
    if (!display.GetSettings(settings))
        return;
    const HIKARI::GameProjectDisplaySettings before = settings;
    if ((settings.windowMode != HIKARI::GameProjectWindowMode::Windowed) != data.fullscreen)
        settings.windowMode =
            data.fullscreen ? HIKARI::GameProjectWindowMode::Borderless : HIKARI::GameProjectWindowMode::Windowed;
    SetGraphics(display, data.performance, settings);
    if (settings == before)
        return;
    const auto result = display.Apply(settings);
    GameLog::InfoBounded<192>("Settings", "ApplyDisplay fullscreen=%d performance=%d aa=%d dlss=%d result=%d",
                              data.fullscreen ? 1 : 0, data.performance ? 1 : 0,
                              static_cast<int>(settings.antiAliasing), static_cast<int>(settings.dlssQuality),
                              static_cast<int>(result));
}

// 保存があれば読んで効かせる。無ければ、窓はいまの状態のままにし、描画は画質優先にする。
void Load(SettingsMenu& menu) {
    if (HIKARI::Save::Exists(kSlot) && HIKARI::Save::Read(kSlot, menu.data)) {
        menu.data.volume = std::clamp(menu.data.volume, 0, kVolumeSteps);
        ApplyDisplay(menu.data);
        ApplyVolume(menu.data);
        return;
    }
    HIKARI::GameProjectDisplaySettings settings{};
    if (HIKARI::Extend::CurrentWorld().GetDisplaySettings().GetSettings(settings))
        menu.data.fullscreen = settings.windowMode != HIKARI::GameProjectWindowMode::Windowed;
    ApplyDisplay(menu.data);
}

void Open(SettingsMenu& menu) {
    menu.open = true;
    menu.openRequested = false;
    menu.closeArmed = false;
    menu.selected = kScreenRow;
    menu.navigateHeld = true; // 開いた時に倒していた向きは数えない。
    menu.pointerKnown = false;
    HIKARI::Input::SetContext(kUiContext, true);
    if (!menu.onTitle) {
        // 止めている間も描画のフレームは回り、戦いの入力（攻撃・回避・視点など）は読まれて溜まる。開いている間は切る。
        HIKARI::Input::SetContext(kGameplayContext, false);
        HIKARI::Time::Pause(true);
    }
    GameLog::InfoBounded<96>("Settings", "Open title=%d", menu.onTitle ? 1 : 0);
}

// 閉じて値を保存する。戦場では、閉じるのに押したボタン（決定・取り消しは戦いの回避・跳びなどにも付いている）が戦いへ
// 漏れないよう、離されるまでゲームを止めたまま待つ（Release）。
void Close(SettingsMenu& menu) {
    menu.open = false;
    menu.releasing = !menu.onTitle;
    const bool saved = HIKARI::Save::Write(kSlot, menu.data);
    GameLog::InfoBounded<160>("Settings", "Close fullscreen=%d performance=%d volume=%d clock=%d saved=%d",
                              menu.data.fullscreen ? 1 : 0, menu.data.performance ? 1 : 0, menu.data.volume,
                              menu.data.showClock ? 1 : 0, saved ? 1 : 0);
}

// 閉じるのに使える入力（決定・取り消しと、マウスのボタン）が全部離れたか。
bool InputReleased() {
    if (HIKARI::Input::Down("UI.Submit") || HIKARI::Input::Down("UI.Cancel"))
        return false;
    HIKARI::GameProjectPointerState pointer{};
    if (!HIKARI::Extend::CurrentWorld().GetInput().GetPointerState(pointer))
        return true;
    return pointer.primaryDown == 0u && pointer.secondaryDown == 0u;
}

// 戦場で閉じた後、入力が離れた：入力を戦いへ戻し、ゲームを動かす（タイトルは自分の間ずっと UI の入力を使うので、
// ここへは来ない）。
void Release(SettingsMenu& menu) {
    menu.releasing = false;
    HIKARI::Input::SetContext(kUiContext, false);
    HIKARI::Input::SetContext(kGameplayContext, true);
    HIKARI::Time::Pause(false);
    GameLog::Info("Settings", "Release");
}

void Change(SettingsMenu& menu, int row, int step) {
    if (row == kScreenRow) {
        menu.data.fullscreen = !menu.data.fullscreen;
        ApplyDisplay(menu.data);
    } else if (row == kGraphicsRow) {
        menu.data.performance = !menu.data.performance;
        ApplyDisplay(menu.data);
    } else if (row == kClockRow) {
        menu.data.showClock = !menu.data.showClock;
    } else if (row == kVolumeRow) {
        const int next = std::clamp(menu.data.volume + step, 0, kVolumeSteps);
        if (next == menu.data.volume)
            return;
        menu.data.volume = next;
        ApplyVolume(menu.data);
    }
    UiSound::Submit();
    GameLog::InfoBounded<128>("Settings", "Change fullscreen=%d performance=%d volume=%d clock=%d",
                              menu.data.fullscreen ? 1 : 0, menu.data.performance ? 1 : 0, menu.data.volume,
                              menu.data.showClock ? 1 : 0);
}

float RowY(const SettingsMenu& menu, int row) { return menu.rowTopY + menu.rowGap * static_cast<float>(row); }

// 閉じる時は false。
bool Control(SettingsMenu& menu) {
    const HIKARI::Vec3 stick = HIKARI::Input::Move("UI.Navigate");
    const float strength = std::max(std::abs(stick.x), std::abs(stick.z));
    if (!menu.navigateHeld && strength >= kNavigatePress) {
        menu.navigateHeld = true;
        if (std::abs(stick.z) >= std::abs(stick.x)) {
            menu.selected = (menu.selected + (stick.z > 0.0f ? kRowCount - 1 : 1)) % kRowCount;
            UiSound::Select();
        } else {
            Change(menu, menu.selected, stick.x > 0.0f ? 1 : -1);
        }
    } else if (menu.navigateHeld && strength <= kNavigateRelease) {
        menu.navigateHeld = false;
    }

    // マウス：動いた時だけ、重ねた項目を選ぶ（止まったマウスの下の項目へ、キーやスティックの選びを毎フレーム引き戻さない）。
    // 値の項目は、値の左側を押すと下げ、右側を押すと上げる。
    HIKARI::GameProjectPointerState pointer{};
    const bool hasPointer =
        HIKARI::Extend::CurrentWorld().GetInput().GetPointerState(pointer) && pointer.valid != 0u;
    const float pointerX = pointer.normalizedX * kScreenWidth;
    const float pointerY = pointer.normalizedY * kScreenHeight;
    const bool pointerMoved =
        hasPointer && menu.pointerKnown && (pointerX != menu.pointerX || pointerY != menu.pointerY);
    menu.pointerKnown = hasPointer;
    menu.pointerX = pointerX;
    menu.pointerY = pointerY;
    const float left = menu.labelX;
    const float right = menu.valueX + menu.arrowGap + menu.textSize;
    for (int row = 0; row < kRowCount; ++row) {
        const float top = RowY(menu, row) - menu.rowGap * 0.5f;
        if (pointerMoved && pointerX >= left && pointerX <= right && pointerY >= top && pointerY < top + menu.rowGap &&
            menu.selected != row) {
            menu.selected = row;
            UiSound::Select();
        }
        if (HIKARI::Ui::Button("", left, top, right - left, menu.rowGap)) {
            if (row == kBackRow) {
                UiSound::Cancel();
                return false;
            }
            Change(menu, row, pointerX < menu.valueX ? -1 : 1);
        }
    }

    if (HIKARI::Input::Pressed("UI.Submit")) {
        if (menu.selected == kBackRow) {
            UiSound::Cancel();
            return false;
        }
        // 音量は決定では回らない（左右で変える）。
        if (menu.selected != kVolumeRow)
            Change(menu, menu.selected, 1);
    }
    // 取り消しで閉じる（メニューの P / Start も取り消しに付けてある。戦場では開いている間、戦いの入力は切ってある）。
    // 開いた後に取り消しを一度離すまでは読まない：UI の入力は開いた次のフレームから効くので、開くのに押したままの
    // P / Start が、その時に取り消しの「押した」と読まれる。
    if (!menu.closeArmed) {
        menu.closeArmed = !HIKARI::Input::Down("UI.Cancel");
        return true;
    }
    if (HIKARI::Input::Pressed("UI.Cancel")) {
        UiSound::Cancel();
        return false;
    }
    return true;
}

void Centered(SpriteFont& font, std::string_view text, float x, float middle, float size, HIKARI::Color color) {
    SpriteText::Draw(font, text, x - SpriteText::Measure(font, text, size) * 0.5f, middle - size * 0.5f, size, color);
}

void Draw(const SettingsMenu& menu, SpriteFont& font) {
    // 窓の縦横比が 16:9 でない時も隙間が出ないよう、論理の画面より外まで塗る。
    SpriteText::Box(font, -kScreenWidth, -kScreenHeight, kScreenWidth * 3.0f, kScreenHeight * 3.0f,
                    menu.onTitle ? menu.titleShadeColor : menu.shadeColor);
    Centered(font, menu.titleText, kScreenWidth * 0.5f, menu.headingY, menu.headingSize, menu.selectedColor);
    const std::string volume = std::to_string(menu.data.volume);
    for (int row = 0; row < kRowCount; ++row) {
        const float middle = RowY(menu, row);
        const bool selected = row == menu.selected;
        const HIKARI::Color color = selected ? menu.selectedColor : menu.textColor;
        if (selected)
            SpriteText::Box(font, menu.labelX - 36.0f, middle - 20.0f, 4.0f, 40.0f, menu.markColor);
        const std::string& label = row == kScreenRow     ? menu.screenText
                                   : row == kGraphicsRow ? menu.graphicsText
                                   : row == kVolumeRow   ? menu.volumeText
                                   : row == kClockRow    ? menu.clockText
                                                         : menu.backText;
        SpriteText::Draw(font, label, menu.labelX, middle - menu.textSize * 0.5f, menu.textSize, color);
        if (row == kBackRow)
            continue;
        const std::string& value = row == kVolumeRow  ? volume
                                   : row == kClockRow ? (menu.data.showClock ? menu.clockOnText : menu.clockOffText)
                                   : row == kGraphicsRow
                                       ? (menu.data.performance ? menu.performanceText : menu.qualityText)
                                       : (menu.data.fullscreen ? menu.fullscreenText : menu.windowText);
        Centered(font, value, menu.valueX, middle, menu.textSize, color);
        Centered(font, "<", menu.valueX - menu.arrowGap, middle, menu.textSize, color);
        Centered(font, ">", menu.valueX + menu.arrowGap, middle, menu.textSize, color);
    }
}

// 右上の戦いの時計：戦場で「する」の時、ボス戦が始まってから（Fight.State が開始待ちでない間）、演出の間を除いて出す。
// 半角の字はどれも同じ送り幅なので、数字が変わっても字の位置は揺れない。
void DrawClock(const SettingsMenu& menu, SpriteFont& font) {
    if (menu.onTitle || !menu.data.showClock || FlowCutscene::Playing())
        return;
    const auto state = static_cast<FlowPhase>(HIKARI::Params::GetInt(kFightStateVariable, 0));
    // 戦いの前と、勝ち負けが決まった後（決着の画面にタイムが出る）は出さない。
    if (state != FlowPhase::Fighting)
        return;
    const std::string text = BattleClock::Format(HIKARI::Params::GetFloat(kFightSecondsVariable, 0.0f));
    SpriteText::Draw(font, text, menu.clockRight - SpriteText::Measure(font, text, menu.clockSize), menu.clockTop,
                     menu.clockSize, menu.clockColor);
}

} // namespace

void SettingsMenu::OnStart() {
    openRequested = false;
    open = false;
    onTitle = Get<TitleScreen>() != nullptr;
    Load(*this);
}

void SettingsMenu::OnDestroy() {
    if (open)
        Close(*this);
    if (releasing)
        Release(*this);
}

void SettingsMenuSystem::LateUpdate() {
    HIKARI::ForEach<SettingsMenu>([](HIKARI::Entity entity, SettingsMenu& menu) {
        SpriteFont* font = entity.Get<SpriteFont>();
        if (font == nullptr)
            return;
        // 時計は設定画面より先に描く（開いている間は、設定画面の暗さの下になる）。
        DrawClock(menu, *font);
        if (menu.releasing) {
            if (InputReleased())
                Release(menu);
            return;
        }
        if (!menu.open) {
            // 戦場ではメニューの入力で開く（Shift と一緒の時は、チュートリアルを飛ばす確かめ用の入力）。
            // 飛ばせる演出の間は開かない（同じ入力が演出を飛ばすのに使われる）。負けた後のやり直しの選びが出ている間も
            // 開かない。
            const bool pressed = !menu.onTitle && HIKARI::Input::Pressed("Gameplay.Menu") &&
                                 !HIKARI::Input::Down("Gameplay.Sprint") && !FlowCutscene::Playing() &&
                                 !RetryMenuRules::Shown();
            if (!menu.openRequested && !pressed)
                return;
            // 開いたフレームは、開くのに使った入力を読まない。
            Open(menu);
        } else if (!Control(menu)) {
            Close(menu);
            return;
        }
        Draw(menu, *font);
    });
}

} // namespace Project_TD2_2
