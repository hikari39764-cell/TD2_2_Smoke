#include "SettingsMenu.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Game/Ui.h"
#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/DisplaySettingsView.h"
#include "../Audio/BattleMusic.h"
#include "../Common/GameLog.h"
#include "../Common/SessionMemory.h"
#include "../Flow/BattleClock.h"
#include "../Flow/FlowComponent.h"
#include "../Flow/FlowCutscene.h"
#include "../Flow/FlowSystem.h"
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
constexpr int kVolumeSteps = 10;
// 項目の数の基本（タイトル）。これより多い時（戦場）は compactRowGap で詰め、並びの真ん中を同じ高さに置く。
constexpr int kBaseRows = 5;
constexpr int kMaxRows = 7;
// 確かめの答えの押せる範囲：答えの真ん中から左右へ、choiceGap のこの割合。
constexpr float kChoiceHalfShare = 0.8f;

// 項目の種類。
enum class Row { Screen, Graphics, Volume, Clock, Retry, Title, Back };

struct RowList {
    Row items[kMaxRows]{};
    int count = 0;
};

// いま出す項目。戦場で決着の前だけ、戻るの上に、やり直すと（やり直しの選びにタイトルの場面が入っていれば）タイトルに
// 戻るを入れる。
RowList ListRows(const SettingsMenu& menu) {
    RowList rows;
    for (const Row row : {Row::Screen, Row::Graphics, Row::Volume, Row::Clock})
        rows.items[rows.count++] = row;
    if (!menu.onTitle && FlowSystem::CanLeaveFromPause()) {
        rows.items[rows.count++] = Row::Retry;
        if (RetryMenuRules::TitleScene() != nullptr)
            rows.items[rows.count++] = Row::Title;
    }
    rows.items[rows.count++] = Row::Back;
    return rows;
}

bool IsLeaveRow(Row row) { return row == Row::Retry || row == Row::Title; }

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
    menu.selected = 0;
    menu.navigateHeld = true; // 開いた時に倒していた向きは数えない。
    menu.pointerKnown = false;
    menu.asking = SettingsLeave::None;
    menu.leaving = SettingsLeave::None;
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

// 値の項目の値を変える（値の無い項目では何もしない）。
void Change(SettingsMenu& menu, Row row, int step) {
    if (row == Row::Screen) {
        menu.data.fullscreen = !menu.data.fullscreen;
        ApplyDisplay(menu.data);
    } else if (row == Row::Graphics) {
        menu.data.performance = !menu.data.performance;
        ApplyDisplay(menu.data);
    } else if (row == Row::Clock) {
        menu.data.showClock = !menu.data.showClock;
    } else if (row == Row::Volume) {
        const int next = std::clamp(menu.data.volume + step, 0, kVolumeSteps);
        if (next == menu.data.volume)
            return;
        menu.data.volume = next;
        ApplyVolume(menu.data);
    } else {
        return;
    }
    UiSound::Submit();
    GameLog::InfoBounded<128>("Settings", "Change fullscreen=%d performance=%d volume=%d clock=%d",
                              menu.data.fullscreen ? 1 : 0, menu.data.performance ? 1 : 0, menu.data.volume,
                              menu.data.showClock ? 1 : 0);
}

float RowGap(const SettingsMenu& menu, int count) { return count > kBaseRows ? menu.compactRowGap : menu.rowGap; }

// 項目の縦の真ん中。5 つの時は rowTopY から rowGap ずつ下がる。多い時も、並びの真ん中を 5 つの時と同じ高さに置く。
float RowY(const SettingsMenu& menu, int index, int count) {
    const float middle = menu.rowTopY + menu.rowGap * 0.5f * static_cast<float>(kBaseRows - 1);
    return middle + RowGap(menu, count) * (static_cast<float>(index) - 0.5f * static_cast<float>(count - 1));
}

float ChoiceX(const SettingsMenu& menu, bool yes) {
    return kScreenWidth * 0.5f + (yes ? -menu.choiceGap : menu.choiceGap);
}

// やり直す・タイトルに戻るを選んだ：確かめを、いいえを選んだ所から出す（倒したままのスティックは数えない）。
void Ask(SettingsMenu& menu, Row row) {
    menu.asking = row == Row::Retry ? SettingsLeave::Retry : SettingsLeave::Title;
    menu.askYes = false;
    menu.navigateHeld = true;
    UiSound::Submit();
    GameLog::InfoBounded<64>("Settings", "Ask target=%s", row == Row::Retry ? "Retry" : "Title");
}

// はいで決めた：画面を覆い始め、曲を同じ長さで消し始める。場面は覆いきってから頼む（StepLeave）。
void BeginLeave(SettingsMenu& menu) {
    menu.leaving = menu.asking;
    menu.leaveTime = 0.0f;
    menu.leaveRequested = false;
    menu.leaveRejectedLogged = false;
    UiSound::Submit();
    LeaveBattleMusic(menu.leaveSeconds);
    GameLog::InfoBounded<64>("Settings", "Leave target=%s",
                             menu.leaving == SettingsLeave::Retry ? "Retry" : "Title");
}

// 確かめの操作：左右で答えを選び（左がはい）、上下でも替え、決定で決める。取り消し（P / Start も）はいいえ。
// マウスは、動いた時に重ねた答えを選び、押すとその答えで決める。
void ControlAsk(SettingsMenu& menu, bool pointerMoved, float pointerX, float pointerY, bool cancel) {
    const HIKARI::Vec3 stick = HIKARI::Input::Move("UI.Navigate");
    const float strength = std::max(std::abs(stick.x), std::abs(stick.z));
    if (!menu.navigateHeld && strength >= kNavigatePress) {
        menu.navigateHeld = true;
        const bool yes = std::abs(stick.x) >= std::abs(stick.z) ? stick.x < 0.0f : !menu.askYes;
        if (yes != menu.askYes) {
            menu.askYes = yes;
            UiSound::Select();
        }
    } else if (menu.navigateHeld && strength <= kNavigateRelease) {
        menu.navigateHeld = false;
    }
    int chosen = -1; // 1 ははい、0 はいいえ。
    const float half = menu.choiceGap * kChoiceHalfShare;
    const float top = menu.choiceY - menu.rowGap * 0.5f;
    for (const bool yes : {true, false}) {
        const float left = ChoiceX(menu, yes) - half;
        if (pointerMoved && pointerX >= left && pointerX <= left + half * 2.0f && pointerY >= top &&
            pointerY < top + menu.rowGap && menu.askYes != yes) {
            menu.askYes = yes;
            UiSound::Select();
        }
        if (HIKARI::Ui::Button("", left, top, half * 2.0f, menu.rowGap))
            chosen = yes ? 1 : 0;
    }
    if (chosen < 0 && HIKARI::Input::Pressed("UI.Submit"))
        chosen = menu.askYes ? 1 : 0;
    if (chosen < 0 && cancel)
        chosen = 0;
    if (chosen == 1) {
        BeginLeave(menu);
    } else if (chosen == 0) {
        menu.asking = SettingsLeave::None;
        menu.navigateHeld = true;
        UiSound::Cancel();
    }
}

// 閉じる時は false。
bool Control(SettingsMenu& menu) {
    const RowList rows = ListRows(menu);
    menu.selected = std::clamp(menu.selected, 0, rows.count - 1);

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

    // 取り消し（メニューの P / Start も取り消しに付けてある。戦場では開いている間、戦いの入力は切ってある）。
    // 開いた後に取り消しを一度離すまでは読まない：UI の入力は開いた次のフレームから効くので、開くのに押したままの
    // P / Start が、その時に取り消しの「押した」と読まれる。
    const bool cancel = menu.closeArmed && HIKARI::Input::Pressed("UI.Cancel");
    if (!menu.closeArmed)
        menu.closeArmed = !HIKARI::Input::Down("UI.Cancel");

    if (menu.asking != SettingsLeave::None) {
        ControlAsk(menu, pointerMoved, pointerX, pointerY, cancel);
        return true;
    }

    const HIKARI::Vec3 stick = HIKARI::Input::Move("UI.Navigate");
    const float strength = std::max(std::abs(stick.x), std::abs(stick.z));
    if (!menu.navigateHeld && strength >= kNavigatePress) {
        menu.navigateHeld = true;
        if (std::abs(stick.z) >= std::abs(stick.x)) {
            menu.selected = (menu.selected + (stick.z > 0.0f ? rows.count - 1 : 1)) % rows.count;
            UiSound::Select();
        } else {
            Change(menu, rows.items[menu.selected], stick.x > 0.0f ? 1 : -1);
        }
    } else if (menu.navigateHeld && strength <= kNavigateRelease) {
        menu.navigateHeld = false;
    }

    const float left = menu.labelX;
    const float right = menu.valueX + menu.arrowGap + menu.textSize;
    const float gap = RowGap(menu, rows.count);
    for (int index = 0; index < rows.count; ++index) {
        const Row row = rows.items[index];
        const float top = RowY(menu, index, rows.count) - gap * 0.5f;
        if (pointerMoved && pointerX >= left && pointerX <= right && pointerY >= top && pointerY < top + gap &&
            menu.selected != index) {
            menu.selected = index;
            UiSound::Select();
        }
        if (HIKARI::Ui::Button("", left, top, right - left, gap)) {
            if (row == Row::Back) {
                UiSound::Cancel();
                return false;
            }
            if (IsLeaveRow(row)) {
                Ask(menu, row);
                return true;
            }
            Change(menu, row, pointerX < menu.valueX ? -1 : 1);
        }
    }

    if (HIKARI::Input::Pressed("UI.Submit")) {
        const Row row = rows.items[menu.selected];
        if (row == Row::Back) {
            UiSound::Cancel();
            return false;
        }
        if (IsLeaveRow(row)) {
            Ask(menu, row);
            return true;
        }
        // 音量は決定では回らない（左右で変える）。
        if (row != Row::Volume)
            Change(menu, row, 1);
    }
    if (cancel) {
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
    const RowList rows = ListRows(menu);
    for (int index = 0; index < rows.count; ++index) {
        const Row row = rows.items[index];
        const float middle = RowY(menu, index, rows.count);
        const bool selected = index == menu.selected;
        const HIKARI::Color color = selected ? menu.selectedColor : menu.textColor;
        if (selected)
            SpriteText::Box(font, menu.labelX - 36.0f, middle - 20.0f, 4.0f, 40.0f, menu.markColor);
        const std::string& label = row == Row::Screen     ? menu.screenText
                                   : row == Row::Graphics ? menu.graphicsText
                                   : row == Row::Volume   ? menu.volumeText
                                   : row == Row::Clock    ? menu.clockText
                                   : row == Row::Retry    ? menu.retryText
                                   : row == Row::Title    ? menu.leaveTitleText
                                                          : menu.backText;
        SpriteText::Draw(font, label, menu.labelX, middle - menu.textSize * 0.5f, menu.textSize, color);
        if (row == Row::Back || IsLeaveRow(row))
            continue;
        const std::string& value = row == Row::Volume  ? volume
                                   : row == Row::Clock ? (menu.data.showClock ? menu.clockOnText : menu.clockOffText)
                                   : row == Row::Graphics
                                       ? (menu.data.performance ? menu.performanceText : menu.qualityText)
                                       : (menu.data.fullscreen ? menu.fullscreenText : menu.windowText);
        Centered(font, value, menu.valueX, middle, menu.textSize, color);
        Centered(font, "<", menu.valueX - menu.arrowGap, middle, menu.textSize, color);
        Centered(font, ">", menu.valueX + menu.arrowGap, middle, menu.textSize, color);
    }
    if (menu.asking == SettingsLeave::None)
        return;
    // 確かめ：項目の上にもう一度暗さをかけ、確かめの文と、はい・いいえを出す。
    SpriteText::Box(font, -kScreenWidth, -kScreenHeight, kScreenWidth * 3.0f, kScreenHeight * 3.0f, menu.shadeColor);
    const std::string& ask = menu.asking == SettingsLeave::Retry ? menu.retryAskText : menu.leaveTitleAskText;
    Centered(font, ask, kScreenWidth * 0.5f, menu.askY, menu.headingSize, menu.selectedColor);
    for (const bool yes : {true, false}) {
        const bool selected = yes == menu.askYes;
        const HIKARI::Color color = selected ? menu.selectedColor : menu.textColor;
        const std::string& text = yes ? menu.yesText : menu.noText;
        const float x = ChoiceX(menu, yes);
        Centered(font, text, x, menu.choiceY, menu.textSize, color);
        if (selected)
            SpriteText::Box(font, x - SpriteText::Measure(font, text, menu.textSize) * 0.5f - 36.0f,
                            menu.choiceY - 20.0f, 4.0f, 40.0f, menu.markColor);
    }
}

// はいで決めた後：設定画面の上の覆いを濃くしていき、覆いきって、決定・取り消し・マウスのボタンが離れてから場面を頼む
// （押したままの入力が次の場面で「押した」と読まれないように）。頼んだ後も、場面が替わるまで覆ったままにする。やり直す
// 時は、次の場面がこの色から明けるよう覚えておく（タイトルの「ボス戦から」と同じ明け）。
void StepLeave(SettingsMenu& menu, SpriteFont& font) {
    menu.leaveTime += std::max(0.0f, HIKARI::Extend::CurrentFrame().unscaledDt);
    const float k = menu.leaveSeconds > 0.0f ? std::clamp(menu.leaveTime / menu.leaveSeconds, 0.0f, 1.0f) : 1.0f;
    Draw(menu, font);
    HIKARI::Color cover = menu.leaveColor;
    cover.a *= k * k * (3.0f - 2.0f * k);
    SpriteText::Box(font, -kScreenWidth, -kScreenHeight, kScreenWidth * 3.0f, kScreenHeight * 3.0f, cover);
    if (menu.leaveRequested || k < 1.0f || !InputReleased())
        return;
    const bool toTitle = menu.leaving == SettingsLeave::Title;
    HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
    if (!FlowSystem::LeaveFromPause(world, toTitle)) {
        if (!menu.leaveRejectedLogged) {
            menu.leaveRejectedLogged = true;
            GameLog::Warn("Settings", "場面の移りが受け付けられません。受け付けられるまで頼み直します");
        }
        return;
    }
    menu.leaveRequested = true;
    if (toTitle)
        return;
    if (SessionMemory* memory = CurrentSessionMemory()) {
        memory->fightEndCover = kStartCover;
        memory->startCoverColor[0] = menu.leaveColor.r;
        memory->startCoverColor[1] = menu.leaveColor.g;
        memory->startCoverColor[2] = menu.leaveColor.b;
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
        if (menu.leaving != SettingsLeave::None) {
            StepLeave(menu, *font);
            return;
        }
        if (menu.releasing) {
            if (InputReleased())
                Release(menu);
            return;
        }
        if (!menu.open) {
            // 戦場ではメニューの入力で開く（Shift と一緒の時は、チュートリアルを飛ばす確かめ用の入力）。
            // プレイヤーを止めて流す演出の間は開かない（演出は跳ぶ入力の長押しで飛ばす）。負けた後のやり直しの選びが
            // 出ている間も開かない。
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
