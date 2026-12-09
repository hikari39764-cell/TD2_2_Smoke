#include "TitleScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Game/Ui.h"
#include "../Common/GameLog.h"
#include "../Common/SessionMemory.h"
#include "../Common/VfxPlayback.h"
#include "../Ranking/RankingBoard.h"
#include "../Settings/SettingsMenu.h"
#include "../Ui/SpriteFont.h"
#include "../Ui/SpriteText.h"
#include "../Ui/UiSounds.h"

namespace Project_TD2_2 {
namespace {

constexpr float kScreenWidth = 1920.0f;
constexpr float kScreenHeight = 1080.0f;
constexpr int kMainButtonCount = 4;
constexpr int kStartButton = 0;
constexpr int kRankingButton = 1;
constexpr int kSettingsButton = 2;
constexpr int kQuitButton = 3;
// はじめるの後の選びのボタン。
constexpr int kStartMenuCount = 3;
constexpr int kTutorialButton = 0;
constexpr int kBossButton = 1;
constexpr int kBackButton = 2;
// UI の入力（ProjectSettings/Input/ui.inputmap.json）。始めは切れているので、この画面の間だけ入れる。
constexpr std::string_view kUiContext = "UI";
constexpr std::string_view kNavigateAction = "UI.Navigate";
constexpr std::string_view kSubmitAction = "UI.Submit";
constexpr std::string_view kCancelAction = "UI.Cancel";
// 上下の倒しを 1 回と数える深さ（倒しきりを 1）と、戻ったと見る深さ。
constexpr float kNavigatePress = 0.5f;
constexpr float kNavigateRelease = 0.3f;
// 始めの黒の間を数える時、1 フレームに数える時間の上限 (秒)。場面の読み込みで 1 フレームが長くなっても、
// 黒のまま待つ時間が一気に過ぎて、できかけの煙が見えないようにする。
constexpr float kMaxStepSeconds = 1.0f / 20.0f;
// 題字の後ろの明るみを描く楕円の枚数と、1 枚ごとに縮める割合（glowWidth・glowHeight に対して）。
constexpr int kGlowLayers = 5;
constexpr float kGlowShrink = 0.15f;

HIKARI::Color Faded(HIKARI::Color color, float alpha) {
    color.a *= alpha;
    return color;
}

float Ramp(float time, float seconds) { return seconds > 0.0f ? std::clamp(time / seconds, 0.0f, 1.0f) : 1.0f; }

// UTF-8 の 1 字の長さ（先頭のバイトから）。
size_t CharLength(uint8_t lead) {
    if (lead >= 0xF0u)
        return 4;
    if (lead >= 0xE0u)
        return 3;
    if (lead >= 0xC0u)
        return 2;
    return 1;
}

// 字の間に spacing (px) を足して並べる。draw が false なら幅だけ量る。並べた幅を返す。
float Spaced(SpriteFont& font, std::string_view text, float x, float y, float size, float spacing, HIKARI::Color color,
             bool draw) {
    float advance = 0.0f;
    bool first = true;
    while (!text.empty()) {
        const size_t length = std::min(CharLength(static_cast<uint8_t>(text[0])), text.size());
        const std::string_view one = text.substr(0, length);
        text.remove_prefix(length);
        if (!first)
            advance += spacing;
        first = false;
        advance +=
            draw ? SpriteText::Draw(font, one, x + advance, y, size, color) : SpriteText::Measure(font, one, size);
    }
    return advance;
}

// 絵の横 u0..u1 の所を、真ん中 (centerX, centerY)・大きさ width × height で描く。rotation（ラジアン）で真ん中を軸に回す。
void DrawImage(const HIKARI::Texture& texture, float centerX, float centerY, float width, float height,
               HIKARI::Color color, float u0 = 0.0f, float u1 = 1.0f, float rotation = 0.0f) {
    if (!texture.IsSet() || color.a <= 0.0f || width <= 0.0f || height <= 0.0f)
        return;
    HIKARI::Ui::ImageStyle style{};
    style.tint = color;
    style.u0 = u0;
    style.u1 = u1;
    style.rotation = rotation;
    (void)HIKARI::Ui::Image(texture, centerX - width * 0.5f, centerY - height * 0.5f, width, height, style);
}

float ButtonTextX(const TitleScreen& title) { return title.buttonLeftX + title.markWidth + title.markGap; }

int ButtonCount(const TitleScreen& title) { return title.startMenu ? kStartMenuCount : kMainButtonCount; }

const std::string& ButtonText(const TitleScreen& title, int button) {
    if (title.startMenu)
        return button == kTutorialButton ? title.tutorialStartText
               : button == kBossButton   ? title.bossStartText
                                         : title.backText;
    return button == kStartButton      ? title.startText
           : button == kRankingButton  ? title.rankingText
           : button == kSettingsButton ? title.settingsText
                                       : title.quitText;
}

float ButtonCenterY(const TitleScreen& title, int button) {
    return title.buttonTopY + title.buttonGap * static_cast<float>(button);
}

// マウスの指す所（1920 × 1080 の論理ピクセル）。読めなければ false。
bool PointerAt(float& x, float& y) {
    HIKARI::GameProjectPointerState pointer{};
    if (!HIKARI::Extend::CurrentWorld().GetInput().GetPointerState(pointer) || pointer.valid == 0u)
        return false;
    x = pointer.normalizedX * kScreenWidth;
    y = pointer.normalizedY * kScreenHeight;
    return true;
}

// 画面いっぱいに塗る。窓の縦横比が 16:9 でない時も隙間が出ないよう、論理の画面より外まで塗る。
void Cover(SpriteFont& font, HIKARI::Color color) {
    SpriteText::Box(font, -kScreenWidth, -kScreenHeight, kScreenWidth * 3.0f, kScreenHeight * 3.0f, color);
}

void SetUiInput(bool active) { HIKARI::Input::SetContext(kUiContext, active); }

// はじめるを押した後、画面の横 x (px) にある暗い色の物の濃さ（1 で元のまま、0 で消えた）。広がる煙は画面の右の端から
// 左へ進むので、煙が届く頃から薄れ始める（白い煙の上に、暗い染みとして残らないように）。
float FloodAlpha(const TitleScreen& title, float x) {
    if (title.chosen != kStartButton)
        return 1.0f;
    const float arrive = title.floodSweepSeconds * std::clamp(1.0f - x / kScreenWidth, 0.0f, 1.0f);
    if (title.leaveTime <= arrive)
        return 1.0f;
    const float gone = Ramp(title.leaveTime - arrive, title.floodSoftSeconds);
    return 1.0f - gone * gone * (3.0f - 2.0f * gone);
}

// 順位表：後ろを暗くして、見出し・10 件・戻る（選んでいる字の色と左の印）を描く。
void DrawRanking(const TitleScreen& title, const RankingBoard& board, SpriteFont& font) {
    Cover(font, board.titleShadeColor);
    RankingBoardDraw::Table(board, font, title.ranking, -1, board.titleHeadingY, board.titleRowTopY, 1.0f);
    const float width = SpriteText::Measure(font, title.backText, title.textSize);
    const float left = board.centerX - width * 0.5f;
    SpriteText::Draw(font, title.backText, left, board.titleBackY - title.textSize * 0.5f, title.textSize,
                     title.selectedColor);
    if (title.markWidth > 0.0f && title.markColor.a > 0.0f)
        SpriteText::Box(font, left - title.markGap - title.markWidth, board.titleBackY - title.markHeight * 0.5f,
                        title.markWidth, title.markHeight, title.markColor);
}

// 順位表を開いている間の操作：戻るの押せる範囲（マウス）・決定・取り消しで閉じる。閉じたら true。
bool ControlRanking(const TitleScreen& title, const RankingBoard& board) {
    const float top = board.titleBackY - title.buttonHeight * 0.5f;
    const float left = board.centerX - title.buttonWidth * 0.5f;
    const bool clicked = HIKARI::Ui::Button("", left, top, title.buttonWidth, title.buttonHeight);
    return clicked || HIKARI::Input::Pressed(kSubmitAction) || HIKARI::Input::Pressed(kCancelAction);
}

// 始め方を選んだ：Play の覚え書きを初めからにして、次の場面に始め方を頼み、煙を広げる効果を 1 度出す。
// チュートリアルからは開幕の演出を頼む。ボス戦からは、チュートリアルを終えたことにして（開幕の演出も流れない）、
// ボスの島の戻り場所へ移すことを頼む（TutorialFlowSystem が読む）。
// 流している曲の音量を level（1 はそのまま、0 で止める）にする。エンジンの StopMusic に消える長さを渡しても、次の曲が
// 無いとすぐ止まるので、手綱の音量を自分で下げていく。
void FadeMusic(TitleScreen& title, float level) {
    if (!title.musicHandle.IsPlaying())
        return;
    if (level > 0.0f) {
        title.musicHandle.SetVolume(level * level);
        return;
    }
    title.musicHandle.Stop();
    title.musicHandle = {};
}

void BeginStart(const TitleScreen& title) {
    if (SessionMemory* memory = CurrentSessionMemory()) {
        *memory = SessionMemory{};
        memory->openingPending = !title.fromBoss;
        memory->tutorialDone = title.fromBoss;
        memory->bossStartPending = title.fromBoss;
        // 「ボス戦から」：次の場面は、読み込みの間とボスの島へ置き直す一瞬を、タイトルが沈んだ色で覆ったまま待ち、
        // 置き直しが済んでから明ける（決着の画面の明けを使う）。「はじめる」は開幕の演出が自分で覆う。
        if (title.fromBoss) {
            memory->fightEndCover = kStartCover;
            memory->startCoverColor[0] = title.leaveColor.r;
            memory->startCoverColor[1] = title.leaveColor.g;
            memory->startCoverColor[2] = title.leaveColor.b;
        }
    }
    if (!title.floodEffect.IsSet())
        return;
    const HIKARI::Entity at = title.floodAt.IsAlive() ? title.floodAt : title.Self();
    HIKARI::GameProjectTransform transform{};
    if (!HIKARI::Extend::ObjectOf(at).GetWorldTransform(transform))
        return;
    HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
    if (!VfxPlayback::PlayOneShot(world, title.floodEffect, transform.position))
        GameLog::Warn("Title", "[TitleScreen] 煙を広げる効果を出せません");
}

} // namespace

void TitleScreen::OnStart() {
    selected = kStartButton;
    chosen = -1;
    startMenu = false;
    fromBoss = false;
    rankingOpen = false;
    ranking.clear();
    time = 0.0f;
    leaveTime = 0.0f;
    navigateHeld = false;
    left = false;
    SetUiInput(true);
    musicHandle = {};
    if (music.IsSet()) {
        musicHandle = HIKARI::Audio::PlayMusic(music, musicFadeSeconds);
        if (!musicHandle.IsPlaying())
            GameLog::Warn("Title", "[TitleScreen] 曲を流せません");
    }
    GameLog::Info("Title", "Start");
}

void TitleScreen::OnDestroy() {
    SetUiInput(false);
    FadeMusic(*this, 0.0f);
}

void TitleScreen::Update(float dt) {
    SpriteFont* font = Get<SpriteFont>();
    if (font == nullptr)
        return;
    time += std::min(dt, kMaxStepSeconds);

    // 選ぶ・押す（押した後と、始めに黒のまま待っている間は受けない）。
    const bool waiting = time < blackHoldSeconds;
    SettingsMenu* settings = Get<SettingsMenu>();
    const RankingBoard* board = Get<RankingBoard>();
    // 順位表を開いている間は、戻るだけを受ける。
    bool rankingClosed = false;
    if (rankingOpen && (board == nullptr || ControlRanking(*this, *board))) {
        rankingOpen = false;
        rankingClosed = true;
        navigateHeld = true;
        UiSound::Cancel();
        GameLog::Info("Title", "RankingClose");
    }
    // 設定画面・順位表が開いている間は、後ろのボタンは受けない。順位表を閉じたフレームも受けない（閉じた決定を
    // 後ろのボタンがもう一度受けて、選んでいるランキングをまた開いてしまう）。
    const bool covered =
        rankingOpen || rankingClosed || (settings != nullptr && (settings->open || settings->openRequested));
    const int buttonCount = ButtonCount(*this);
    if (chosen < 0 && !waiting && !covered) {
        const float vertical = HIKARI::Input::Move(kNavigateAction).z;
        if (!navigateHeld && std::abs(vertical) >= kNavigatePress) {
            navigateHeld = true;
            // 上へ倒すと前のボタン、下へ倒すと次のボタン（端で回る）。
            selected = (selected + (vertical > 0.0f ? buttonCount - 1 : 1)) % buttonCount;
            UiSound::Select();
        } else if (navigateHeld && std::abs(vertical) <= kNavigateRelease) {
            navigateHeld = false;
        }
        float pointerX = 0.0f, pointerY = 0.0f;
        const bool hasPointer = PointerAt(pointerX, pointerY);
        int pressed = -1;
        for (int button = 0; button < buttonCount; ++button) {
            const float boxLeft = buttonLeftX;
            const float boxTop = ButtonCenterY(*this, button) - buttonHeight * 0.5f;
            if (hasPointer && pointerX >= boxLeft && pointerX <= boxLeft + buttonWidth && pointerY >= boxTop &&
                pointerY <= boxTop + buttonHeight && selected != button) {
                selected = button;
                UiSound::Select();
            }
            // エンジンのボタンは押せる範囲にだけ使う（字は ttf ではなく、下で SpriteFont で描く）。
            if (HIKARI::Ui::Button("", boxLeft, boxTop, buttonWidth, buttonHeight))
                pressed = button;
        }
        if (pressed < 0 && HIKARI::Input::Pressed(kSubmitAction))
            pressed = selected;
        // はじめるの後の選びでは、取り消しの入力でも戻る。
        if (pressed < 0 && startMenu && HIKARI::Input::Pressed(kCancelAction))
            pressed = kBackButton;
        if (pressed == kBackButton)
            UiSound::Cancel();
        else if (pressed >= 0)
            UiSound::Submit();
        if (pressed >= 0 && startMenu) {
            GameLog::InfoBounded<96>("Title", "Choose button=%s",
                                     pressed == kTutorialButton ? "FromTutorial"
                                     : pressed == kBossButton   ? "FromBoss"
                                                                : "Back");
            if (pressed == kBackButton) {
                startMenu = false;
                selected = kStartButton;
            } else {
                selected = pressed;
                chosen = kStartButton;
                fromBoss = pressed == kBossButton;
                // 曲は煙で覆いきってから消す（Update の終わり）。
                BeginStart(*this);
            }
        } else if (pressed >= 0) {
            selected = pressed;
            GameLog::InfoBounded<96>("Title", "Choose button=%s",
                                     pressed == kStartButton      ? "Start"
                                     : pressed == kRankingButton  ? "Ranking"
                                     : pressed == kSettingsButton ? "Settings"
                                                                  : "Quit");
            if (pressed == kStartButton) {
                startMenu = true;
                selected = kTutorialButton;
            } else if (pressed == kRankingButton) {
                if (board != nullptr) {
                    rankingOpen = true;
                    ranking = RankingStore::Load();
                    GameLog::InfoBounded<64>("Title", "RankingOpen count=%d", static_cast<int>(ranking.size()));
                }
            } else if (pressed == kSettingsButton) {
                if (settings != nullptr)
                    settings->openRequested = true;
            } else {
                chosen = kQuitButton;
            }
        }
    } else if (chosen >= 0) {
        leaveTime += dt;
    }

    // はじめるを押した後は、カメラも物も動かさず、右の流れ落ちる煙の所から、煙だけが左へ広がって画面を覆って行く
    // （BeginStart で出した効果が、場面に置いてある空の流体の域 Title Flood Domain へ煙を注ぐ）。暗い色の物は、煙が届く頃に薄れて消える：題字の後ろの明るみは押してすぐ（黒い地の上では
    // ほとんど見えず、煙の上では暗い染みになる）、ボタンは、その横の位置へ煙が届く頃。題字（漢字・英字）と吊るす線は、
    // 押してすぐ薄れて、煙が広がる前に消える（titleFadeSeconds）。
    const bool starting = chosen == kStartButton;
    const float glowGone = starting ? Ramp(leaveTime, floodSoftSeconds) : 0.0f;
    const float glowAlpha = 1.0f - glowGone * glowGone * (3.0f - 2.0f * glowGone);
    const float titleGone = starting ? Ramp(leaveTime, titleFadeSeconds) : 0.0f;
    const float titleAlpha = 1.0f - titleGone * titleGone * (3.0f - 2.0f * titleGone);
    const float threadAlpha = std::min(FloodAlpha(*this, kanjiCenterX), titleAlpha);
    const float buttonAlpha = FloodAlpha(*this, buttonLeftX + buttonWidth * 0.5f);

    // 地（a が 0 なら塗らず、後ろの 3D の場面を見せる）と、題字の後ろのぼけた明るみ。
    if (backColor.a > 0.0f)
        Cover(*font, backColor);
    // 楕円 1 枚では縁で明るさに段が出るので、大きさを少しずつ縮めた薄い楕円を重ねて、段を細かく散らす。
    if (glowColor.a > 0.0f) {
        const HIKARI::Color layer = Faded(glowColor, glowAlpha / static_cast<float>(kGlowLayers));
        for (int i = 0; i < kGlowLayers; ++i) {
            const float scale = 1.0f - kGlowShrink * static_cast<float>(i);
            const float width = glowWidth * scale, height = glowHeight * scale;
            SpriteText::Soft(*font, glowCenterX - width * 0.5f, glowCenterY - height * 0.5f, width, height, layer);
        }
    }

    // 漢字の題字：一枚の絵を左右に分け、霧の下に咲を重ねる。霧の上には、画面の上から吊るす線。
    const float split = std::clamp(kanjiSplit, 0.0f, 1.0f);
    const float fullWidth = kanjiHeight * kanjiAspect;
    const float upperMiddle = kanjiTopY + kanjiHeight * 0.5f;
    const float lowerMiddle = upperMiddle + kanjiHeight + kanjiGap;
    if (threadWidth > 0.0f && threadColor.a > 0.0f) {
        // 窓が 16:9 より縦に長い時も切れて見えないよう、論理の画面の上より外から引く。
        const float threadBottom = kanjiTopY - threadGap;
        SpriteText::Box(*font, kanjiCenterX - threadWidth * 0.5f, -kScreenHeight, threadWidth,
                        std::max(0.0f, threadBottom + kScreenHeight), Faded(threadColor, threadAlpha));
    }
    const HIKARI::Color kanji = Faded(kanjiColor, titleAlpha);
    DrawImage(kanjiImage, kanjiCenterX, upperMiddle, fullWidth * split, kanjiHeight, kanji, 0.0f, split);
    DrawImage(kanjiImage, kanjiCenterX, lowerMiddle, fullWidth * (1.0f - split), kanjiHeight, kanji, split, 1.0f);

    // 英字の題字：真ん中を軸に回して縦向きにする。
    constexpr float kDegreesToRadians = 3.14159265f / 180.0f;
    DrawImage(logoImage, logoCenterX, logoCenterY, logoLength, logoLength / std::max(logoAspect, 0.01f),
              Faded(logoColor, titleAlpha), 0.0f, 1.0f, logoRotation * kDegreesToRadians);

    // ボタンの字（左揃え）。選んでいるボタンは明るい字にし、字の左に縦の棒を立てる。
    const float spacing = textSize * letterSpacing;
    for (int button = 0; button < buttonCount; ++button) {
        const float middle = ButtonCenterY(*this, button);
        const bool isSelected = button == selected;
        if (isSelected && markWidth > 0.0f && markColor.a > 0.0f)
            SpriteText::Box(*font, buttonLeftX, middle - markHeight * 0.5f, markWidth, markHeight,
                            Faded(markColor, buttonAlpha));
        Spaced(*font, ButtonText(*this, button), ButtonTextX(*this), middle - textSize * 0.5f, textSize, spacing,
               Faded(isSelected ? selectedColor : textColor, buttonAlpha), true);
    }

    if (rankingOpen && board != nullptr)
        DrawRanking(*this, *board, *font);

    // 始めは黒のまま待ってから黒から現れる。押した後は覆っていき、覆いきったら移る：はじめるは、煙が広がる間を置いて
    // から leaveColor で（startLeaveSeconds）、やめるは黒で（fadeOutSeconds）。
    const float fadeIn = waiting ? 1.0f : 1.0f - Ramp(time - blackHoldSeconds, fadeInSeconds);
    const float fadeOut = chosen >= 0 ? Ramp(leaveTime, starting ? startLeaveSeconds : fadeOutSeconds) : 0.0f;
    const float black = std::max(fadeIn, starting ? 0.0f : fadeOut);
    if (black > 0.0f)
        Cover(*font, HIKARI::Color{0.0f, 0.0f, 0.0f, black});
    if (starting) {
        const float start = std::clamp(leaveCoverStart, 0.0f, 1.0f);
        const float share =
            start < 1.0f ? std::clamp((fadeOut - start) / (1.0f - start), 0.0f, 1.0f) : (fadeOut >= 1.0f ? 1.0f : 0.0f);
        const float smooth = share * share * (3.0f - 2.0f * share);
        if (smooth > 0.0f)
            Cover(*font, Faded(leaveColor, smooth));
    }
    // 曲：やめるは黒で覆っていく間に、はじめるは煙で覆いきってから startMusicOutSeconds で消し、消えきるまで覆ったまま
    // 待つ。
    float musicLeft = 0.0f;
    if (chosen >= 0 && !left) {
        musicLeft = starting ? 1.0f - Ramp(leaveTime - startLeaveSeconds, startMusicOutSeconds) : 1.0f - fadeOut;
        FadeMusic(*this, musicLeft);
    }
    if (chosen < 0 || left || fadeOut < 1.0f || musicLeft > 0.0f)
        return;
    left = true;
    SetUiInput(false);
    if (chosen == kQuitButton) {
        GameLog::Info("Title", "Quit");
        HIKARI::Scene::Quit();
        return;
    }
    if (!startScene.IsSet()) {
        GameLog::Warn("Title", "[TitleScreen] はじめるで移る場面が空です");
        return;
    }
    GameLog::InfoBounded<96>("Title", "Load scene=%s fromBoss=%d", startScene.guid, static_cast<int>(fromBoss));
    HIKARI::Scene::Load(std::string_view(startScene.guid));
}

} // namespace Project_TD2_2
