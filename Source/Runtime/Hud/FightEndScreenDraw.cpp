#include "FightEndScreenDraw.h"

#include <algorithm>

#include "HIKARI/Project/UiView.h"
#include "../Common/SessionMemory.h"
#include "../Common/UiLayout.h"
#include "FightEndSmoke.h"
#include "HudDraw.h"

namespace Project_TD2_2::FightEndScreenDraw {
namespace {

using HudDraw::Box;

// 画面の色を抜く要求の識別と優先（ほかに画面の色を抜く要求は無い。同じ物を毎フレーム出す）。
constexpr uint64_t kBackdropSource = 0x5444324855440001ull;
constexpr int32_t kBackdropPriority = 10;
// 覆いの矩形の識別と重ね順。演出の黒い帯（90）・開幕の覆い（89）より上に置く。
constexpr uint64_t kCoverSource = 0x5444324855440002ull;
constexpr int32_t kCoverOrder = 95;
// 覆いの色（SessionMemory::fightEndCover の値）。
constexpr int kCoverNone = 0;
constexpr int kCoverLose = 1;
constexpr int kCoverWin = 2;
constexpr int kCoverStart = kStartCover;
// やり直した後の初めのフレームは読み込みで長くなるので、明けの秒に数える長さに上限を置く（明けを飛ばさない）。
constexpr float kUncoverMaxStep = 1.0f / 30.0f;
// やり直しの選びが出る時に、負けの横帯と字が消えきるまで (秒。選びが見えきるまで（RetryMenu の appearSeconds の既定）と
// 同じ長さ)。
constexpr float kRetrySwapSeconds = 0.4f;
// 確かめ用の勝ちの霧は、1 フレームを 1/60 秒として進める（無頭の実行では実時間の速さが揃わない）。
constexpr float kTestStep = 1.0f / 60.0f;
const Box kScreen{0.0f, 0.0f, UiLayout::kReferenceWidth, UiLayout::kReferenceHeight};

bool IsEnd(FlowPhase phase) { return phase == FlowPhase::Lost || phase == FlowPhase::Won; }

void Cover(const HIKARI::UiView& ui, HIKARI::Color3 color, float alpha) {
    if (!(alpha > 0.002f))
        return;
    HIKARI::GameProjectUiSpriteRequest request{};
    request.sourceId = kCoverSource;
    request.order = kCoverOrder;
    request.flags = HIKARI::kGameProjectUiFillViewport;
    request.width = UiLayout::kReferenceWidth;
    request.height = UiLayout::kReferenceHeight;
    request.tint = {color.r, color.g, color.b, std::min(alpha, 1.0f)};
    (void)ui.SubmitSprite(UiLayout::kSolidTexture, request);
}

// 横帯：真ん中の高さから上下へ開く。fade は全体の濃さ（やり直しの選びへ替わる時に下げる）。
void DrawBand(const FightEndScreen& screen, const HIKARI::Texture& image, float k, float fade = 1.0f) {
    if (!(k > 0.0f) || !(fade > 0.0f))
        return;
    const Box band{screen.bandX, screen.bandY, screen.bandWidth, screen.bandHeight};
    const float height = screen.bandStartHeight + (1.0f - screen.bandStartHeight) * HudDraw::EaseOut(k);
    HudDraw::Whole(image, HudDraw::ScaledY(band, height, band.y + band.height * 0.5f), HudDraw::Ease(k) * fade);
}

// 字：浮かび始めの大きさから 1 へ落ち着き、その後もゆっくり大きくなる。
void DrawWord(const HIKARI::Texture& image, const Box& word, float time, float delay, float seconds, float startScale,
              float drift, float fade = 1.0f) {
    const float k = HudDraw::Progress(time, delay, seconds);
    if (!(k > 0.0f) || !(fade > 0.0f))
        return;
    const float settle = startScale + (1.0f - startScale) * HudDraw::EaseOut(k);
    const float scale = settle * (1.0f + drift * std::max(0.0f, time - delay));
    const Box box = HudDraw::Scaled(word, scale, word.x + word.width * 0.5f, word.y + word.height * 0.5f);
    HudDraw::Whole(image, box, HudDraw::Ease(k) * fade);
}

void DrawLose(const HIKARI::UiView& ui, const FightEndScreen& screen, const HudInput& input) {
    const float t = screen.endSeconds;
    // やり直しの選びがある時は、選びが出る時刻から横帯と字を消していく（色の抜けと四隅の暗さは残す）。
    const float fade =
        input.retryMenu ? 1.0f - HudDraw::Ease(HudDraw::Progress(t, screen.retryMenuSeconds, kRetrySwapSeconds)) : 1.0f;
    const float gray = HudDraw::Progress(t, 0.0f, screen.deathGraySeconds);
    HIKARI::GameProjectUiBackdropRequest backdrop{};
    backdrop.sourceId = kBackdropSource;
    backdrop.priority = kBackdropPriority;
    backdrop.dimAmount = screen.deathDim;
    backdrop.blurRadiusPixels = screen.deathBlur;
    backdrop.desaturation = screen.deathDesaturation;
    backdrop.vignette = 0.0f;
    backdrop.progress = gray;
    backdrop.tint = {screen.deathDimColor.r, screen.deathDimColor.g, screen.deathDimColor.b, 1.0f};
    (void)ui.SubmitBackdrop(backdrop);
    HudDraw::Whole(screen.deathVignette, kScreen, HudDraw::Ease(gray));
    DrawBand(screen, screen.deathBand, HudDraw::Progress(t, screen.deathBandDelay, screen.deathBandSeconds), fade);
    const Box word{screen.deathWordX, screen.deathWordY, screen.deathWordWidth, screen.deathWordHeight};
    DrawWord(screen.deathWord, word, t, screen.deathWordDelay, screen.deathWordSeconds, screen.deathWordStartScale,
             screen.deathWordDrift, fade);
}

// 字の絵が、叩きつけの瞬間に大きい所から 1 へ一気に縮んで決まり、その後ゆっくり大きくなる。
void DrawSlamWord(const FightEndScreen& screen, const Box& word, float age, float fade) {
    if (age < 0.0f)
        return;
    const float k = HudDraw::Progress(age, 0.0f, screen.winWordPopSeconds);
    const float rest = (1.0f - k) * (1.0f - k) * (1.0f - k);
    const float scale = (1.0f + (screen.winWordPopScale - 1.0f) * rest) * (1.0f + screen.winWordDrift * age);
    const Box box = HudDraw::Scaled(word, scale, word.x + word.width * 0.5f, word.y + word.height * 0.5f);
    HudDraw::Whole(screen.winWord, box, HudDraw::Progress(age, 0.0f, screen.winWordPopSeconds * 0.25f) * fade);
}

// retryMenu の時は、選び（タイム）が出る時刻から字と横帯を消していく（明るみは残す）。
void DrawWin(const FightEndScreen& screen, float t, bool retryMenu) {
    const float fade =
        retryMenu ? 1.0f - HudDraw::Ease(HudDraw::Progress(t, screen.winMenuSeconds, kRetrySwapSeconds)) : 1.0f;
    const Box word{screen.winWordX, screen.winWordY, screen.winWordWidth, screen.winWordHeight};
    const float slam = FightEndSmoke::SlamSeconds(screen);
    if (slam >= 0.0f) {
        DrawSlamWord(screen, word, t - slam, fade);
        return;
    }
    HudDraw::Whole(screen.winLight, kScreen, HudDraw::Ease(HudDraw::Progress(t, 0.0f, screen.winLightSeconds)));
    DrawBand(screen, screen.winBand, HudDraw::Progress(t, screen.winBandDelay, screen.winBandSeconds), fade);
    DrawWord(screen.winWord, word, t, screen.winWordDelay, screen.winWordSeconds, screen.winWordStartScale,
             screen.winWordDrift, fade);
}

// やり直した後（とタイトルの「ボス戦から」の後）の場面の初めに、前の場面が沈んだ覆いの色を一度だけ受け取る。
void ReadUncover(FightEndScreen& screen) {
    if (screen.uncoverRead)
        return;
    screen.uncoverRead = true;
    SessionMemory* memory = CurrentSessionMemory();
    if (memory == nullptr)
        return;
    screen.uncover = memory->fightEndCover;
    memory->fightEndCover = kCoverNone;
    if (screen.uncover == kCoverStart) {
        const float* rgb = memory->startCoverColor;
        screen.uncoverColor = {rgb[0], rgb[1], rgb[2]};
    } else {
        screen.uncoverColor = screen.uncover == kCoverWin ? screen.winCoverColor : screen.deathCoverColor;
    }
}

// 置き直しが済むまで（settling）は覆ったまま待ち、済んでから明ける。読み込みの間の場面（チュートリアルの始めの所）と、
// 置き直しの一瞬を見せない。
void DrawUncover(const HIKARI::UiView& ui, FightEndScreen& screen, bool settling, float dt) {
    if (screen.uncover == kCoverNone)
        return;
    if (settling) {
        Cover(ui, screen.uncoverColor, 1.0f);
        return;
    }
    screen.uncoverTime += std::min(dt, kUncoverMaxStep);
    const float k = HudDraw::Progress(screen.uncoverTime, 0.0f, screen.uncoverSeconds);
    Cover(ui, screen.uncoverColor, 1.0f - HudDraw::Ease(k));
    if (k >= 1.0f)
        screen.uncover = kCoverNone;
}

// やり直す時刻に沈みきる覆い。沈み始めたら、次の場面が同じ色から明けるよう覚えておく。やり直しの選びがある時は、
// 選ばれた時に一度に覆う（選んだ後は、すぐ場面を読み直す）。タイトルに戻る時は、次の戦いの場面が明けから始まらない
// よう覚えない。
void DrawCover(const HIKARI::UiView& ui, const FightEndScreen& screen, const HudInput& input) {
    const bool lost = input.phase == FlowPhase::Lost;
    const float start = input.restartSeconds - screen.coverSeconds;
    const float k = input.retryMenu ? (input.retryChosen ? 1.0f : 0.0f)
                                    : HudDraw::Progress(screen.endSeconds, start, screen.coverSeconds);
    if (!(k > 0.0f))
        return;
    Cover(ui, lost ? screen.deathCoverColor : screen.winCoverColor, HudDraw::Ease(k));
    if (input.retryToTitle)
        return;
    if (SessionMemory* memory = CurrentSessionMemory())
        memory->fightEndCover = lost ? kCoverLose : kCoverWin;
}

} // namespace

void Draw(HIKARI::WorldView& world, HIKARI::ObjectView object, FightEndScreen& screen, const HudInput& input) {
    ReadUncover(screen);
    if (input.phase != screen.phaseBefore) {
        screen.phaseBefore = input.phase;
        screen.endSeconds = 0.0f;
    } else if (IsEnd(input.phase)) {
        screen.endSeconds = std::min(1000.0f, screen.endSeconds + input.dt);
    }
    // 確かめ用：決着の前でも、場面が始まって決めた秒から、勝ちの霧と字を出す。
    float testTime = -1.0f;
    if (screen.testWinSmokeAtSeconds > 0.0f && !IsEnd(input.phase)) {
        screen.testClock = std::min(1000.0f, screen.testClock + kTestStep);
        testTime = screen.testClock - screen.testWinSmokeAtSeconds;
    }
    const HIKARI::UiView ui = world.GetUi();
    if (input.phase == FlowPhase::Lost) {
        DrawLose(ui, screen, input);
        FightEndSmoke::Watch(world, screen, input.dt);
    } else if (input.phase == FlowPhase::Won) {
        // 選びがある時は、選ばれるまで覆わない（時刻では沈まない）。
        const bool covering =
            input.retryMenu ? input.retryChosen : screen.endSeconds >= input.restartSeconds - screen.coverSeconds;
        FightEndSmoke::Step(world, object, screen, screen.endSeconds, input.dt, covering);
        DrawWin(screen, screen.endSeconds, input.retryMenu);
    } else if (testTime >= 0.0f) {
        FightEndSmoke::Step(world, object, screen, testTime, kTestStep, false);
        DrawWin(screen, testTime, false);
    } else {
        FightEndSmoke::Watch(world, screen, input.dt);
    }
    if (IsEnd(input.phase)) {
        screen.uncover = kCoverNone;
        DrawCover(ui, screen, input);
    } else {
        DrawUncover(ui, screen, input.settling, input.dt);
    }
}

} // namespace Project_TD2_2::FightEndScreenDraw
