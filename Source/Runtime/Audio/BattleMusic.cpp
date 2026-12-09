#include "BattleMusic.h"

#include <algorithm>
#include <chrono>
#include <cstring>

#include "../Boss/BossParams.h"
#include "../Common/GameLog.h"
#include "../Common/SessionMemory.h"
#include "../Flow/FlowComponent.h"
#include "../Opening/OpeningRules.h"

namespace Project_TD2_2 {
namespace {

// 段が始まってから、その段の演出が始まるのを待つ実時間 (秒)。過ぎても演出が始まらなければ（やり直しで演出の無い段から
// 始めた・演出を切った）、すぐ曲を入れ替える。
constexpr float kShowWaitSeconds = 1.0f;
// 演出の「MusicOut」の区間がこれより短い時は、musicOutSeconds の長さで消す (秒。目印だけ置いた区間)。
constexpr float kShortOutSeconds = 0.2f;

// 段の曲。段 0 は空島の曲。
const HIKARI::Sound& StageMusic(const BattleMusic& music, int stage) {
    if (stage >= 3)
        return music.stageThreeMusic;
    if (stage == 2)
        return music.stageTwoMusic;
    if (stage == 1)
        return music.stageOneMusic;
    return music.islandMusic;
}

bool SameSound(const HIKARI::Sound& a, const HIKARI::Sound& b) { return std::strcmp(a.guid, b.guid) == 0; }

bool Playing(const BattleMusic& music) { return music.islandPlaying || music.playingStage > 0; }

// いま鳴っている曲（空島か段）。何も鳴っていなければ空。
const HIKARI::Sound& PlayingMusic(const BattleMusic& music) {
    static const HIKARI::Sound kNone{};
    if (music.playingStage > 0)
        return StageMusic(music, music.playingStage);
    return music.islandPlaying ? music.islandMusic : kNone;
}

// 段の曲を先に読み込んでおく。エンジンは曲を初めて流す時に、曲を丸ごと読み解いてから鳴らすので（長い曲ほど時間が
// かかる）、その間画が止まる。場面の始め（画が覆われている間）に音量 0 で流してすぐ止めると、読み解いた物がエンジンに
// 残り（同じ曲は二度読まない）、演出の途中で曲を上げる時に止まらない。
void Preload(const HIKARI::Sound& sound, int stage) {
    if (!sound.IsSet())
        return;
    const auto began = std::chrono::steady_clock::now();
    HIKARI::Audio::Play(sound, 0.0f).Stop();
    const std::chrono::duration<double, std::milli> spent = std::chrono::steady_clock::now() - began;
    GameLog::InfoBounded<64>("Audio", "[BattleMusic] Preload stage=%d ms=%.0f", stage, spent.count());
}

// 自分で消している曲を、すぐ止める（消えきった・次の曲を上げる・場面を離れる）。
void FinishFade(BattleMusic& music) {
    if (music.fadeTotal <= 0.0f)
        return;
    music.fadingHandle.Stop();
    music.fadingHandle = {};
    music.fadeTotal = 0.0f;
    music.fadeElapsed = 0.0f;
}

// 自分で消している曲の音量を下げる（描画のフレームごと、実時間で）。音量は残りの割合の 2 乗（初めはゆっくり、終わりは
// 聞こえないほど小さくなってから止まる）。
void StepFade(BattleMusic& music, float realSeconds) {
    if (music.fadeTotal <= 0.0f)
        return;
    music.fadeElapsed += realSeconds;
    const float left = 1.0f - std::clamp(music.fadeElapsed / music.fadeTotal, 0.0f, 1.0f);
    if (left <= 0.0f) {
        FinishFade(music);
        return;
    }
    music.fadingHandle.SetVolume(left * left);
}

// 曲を消す・上げるを頼む。エンジンの曲の移りは、移っている最中に次を頼むと前の曲をぶつ切りにするので、頼んだ移りが
// 終わるまで（busySeconds）次を頼まない。消す時は、エンジンの StopMusic に消える長さを渡しても（次の曲が無いと）前の
// 曲がすぐ止まるので、鳴っている曲の手綱の音量を自分で下げていく（StepFade）。
void Stop(BattleMusic& music, float fadeSeconds) {
    FinishFade(music);
    if (fadeSeconds > 0.0f && music.musicHandle.IsPlaying()) {
        music.fadingHandle = music.musicHandle;
        music.fadeTotal = fadeSeconds;
        music.fadeElapsed = 0.0f;
    } else {
        HIKARI::Audio::StopMusic(0.0f);
    }
    music.musicHandle = {};
    music.islandPlaying = false;
    music.playingStage = 0;
    music.busySeconds = std::max(0.0f, fadeSeconds);
}

// 段の演出が始まった（showKeepsMusic を切った時だけ）：前の曲をゆっくり消す（次の曲は、演出の「Music」から無音の所へ
// 上げる）。
void FadeOut(BattleMusic& music) {
    music.fadedOut = true;
    if (!Playing(music))
        return;
    Stop(music, music.musicOutSeconds);
    GameLog::InfoBounded<96>("Audio", "[BattleMusic] FadeOut stage=%d t=%.2f wait=%.2f", music.pendingStage,
                             HIKARI::Time::Now(), static_cast<double>(music.waitSeconds));
}

// 待っている段の曲を上げる。前の曲が鳴っていれば、前の曲を下げながら同じ長さで上げる（エンジンの曲の入れ替わりは、前の
// 曲と次の曲を重ねて入れ替える）。長さは、演出の「Music」が来た時と、消してあって無音から上げる時は musicInSeconds、
// 演出が無い・飛ばした時は crossFadeSeconds。
void Start(BattleMusic& music) {
    const int stage = music.pendingStage;
    const bool cross = Playing(music);
    const float fade = cross && !music.cueRequested ? music.crossFadeSeconds : music.musicInSeconds;
    music.pendingStage = 0;
    music.outSeconds = -1.0f;
    music.islandPlaying = false;
    music.playingStage = stage;
    FinishFade(music);
    music.musicHandle = HIKARI::Audio::PlayMusic(StageMusic(music, stage), fade);
    if (!music.musicHandle.IsPlaying())
        GameLog::WarnBounded<64>("Audio", "[BattleMusic] 段 %d の曲を流せません", stage);
    music.busySeconds = std::max(0.0f, fade);
    GameLog::InfoBounded<128>("Audio", "[BattleMusic] Play stage=%d t=%.2f wait=%.2f cue=%d cross=%d", stage,
                              HIKARI::Time::Now(), static_cast<double>(music.waitSeconds), music.cueRequested ? 1 : 0,
                              cross ? 1 : 0);
}

// 段が始まった・変わった：次の段の曲へ替える合図を待つ（演出が始まったら前の曲を消す）。空の段・いまと同じ曲の段は、
// いまの曲を流し続ける。
void BeginStage(BattleMusic& music, int stage) {
    const HIKARI::Sound& sound = StageMusic(music, stage);
    if (!sound.IsSet() || (Playing(music) && SameSound(sound, PlayingMusic(music)))) {
        music.pendingStage = 0;
        if (music.playingStage > 0)
            music.playingStage = stage;
        return;
    }
    music.pendingStage = stage;
    music.waitSeconds = 0.0f;
    music.sawCinematic = false;
    music.fadedOut = false;
    music.cueRequested = false;
    GameLog::InfoBounded<64>("Audio", "[BattleMusic] Wait stage=%d t=%.2f", stage, HIKARI::Time::Now());
}

// 勝ち・負け：鳴っている曲を消し、この場面ではもう流さない。
void End(BattleMusic& music, bool won) {
    if (Playing(music))
        Stop(music, won ? music.winFadeSeconds : music.loseFadeSeconds);
    music.pendingStage = 0;
    music.outSeconds = -1.0f;
    music.ended = true;
    GameLog::InfoBounded<64>("Audio", "[BattleMusic] Stop %s", won ? "Won" : "Lost");
}

// 演出の「MusicOut」：鳴っている曲をゆっくり消す（次の曲は、演出の「Music」から無音の所へ上げる）。
void FadeOutRequested(BattleMusic& music) {
    const float fade = music.outSeconds;
    music.outSeconds = -1.0f;
    if (!Playing(music))
        return;
    Stop(music, fade);
    GameLog::InfoBounded<96>("Audio", "[BattleMusic] MusicOut stage=%d t=%.2f fade=%.2f", music.pendingStage,
                             HIKARI::Time::Now(), static_cast<double>(fade));
}

// 開幕の演出を待っているか（タイトルの頼みを開幕がまだ読んでいない・演出が流れている）。
bool OpeningHolds() {
    const SessionMemory* memory = CurrentSessionMemory();
    return (memory != nullptr && memory->openingPending) || OpeningRules::Blocking();
}

// 空島の曲を無音から上げる（場面の始め・開幕の演出の「Music」・演出が済んだ・飛ばした所）。
void StartIsland(BattleMusic& music) {
    music.islandWaiting = false;
    music.musicHandle = HIKARI::Audio::PlayMusic(music.islandMusic, music.islandFadeSeconds);
    if (!music.musicHandle.IsPlaying()) {
        GameLog::Warn("Audio", "[BattleMusic] 空島の曲を流せません");
        return;
    }
    music.islandPlaying = true;
    music.busySeconds = std::max(0.0f, music.islandFadeSeconds);
    GameLog::InfoBounded<64>("Audio", "[BattleMusic] Island t=%.2f cue=%d", HIKARI::Time::Now(),
                             static_cast<int>(music.islandCued));
}

} // namespace

void FadeOutBattleMusic(float seconds) {
    HIKARI::ForEach<BattleMusic>([seconds](HIKARI::Entity, BattleMusic& music) {
        if (music.ended)
            return;
        music.outSeconds = seconds >= kShortOutSeconds ? seconds : music.musicOutSeconds;
    });
}

void LeaveBattleMusic(float seconds) {
    HIKARI::ForEach<BattleMusic>([seconds](HIKARI::Entity, BattleMusic& music) {
        if (music.ended)
            return;
        if (Playing(music))
            Stop(music, seconds);
        music.pendingStage = 0;
        music.outSeconds = -1.0f;
        music.islandWaiting = false;
        music.ended = true;
        GameLog::InfoBounded<64>("Audio", "[BattleMusic] Leave t=%.2f", HIKARI::Time::Now());
    });
}

void CueBattleMusic() {
    HIKARI::ForEach<BattleMusic>([](HIKARI::Entity, BattleMusic& music) {
        if (music.pendingStage <= 0 || music.cueRequested)
            return;
        music.cueRequested = true;
        GameLog::InfoBounded<64>("Audio", "[BattleMusic] Cue stage=%d t=%.2f", music.pendingStage, HIKARI::Time::Now());
    });
}

void CueIslandMusic() {
    HIKARI::ForEach<BattleMusic>([](HIKARI::Entity, BattleMusic& music) {
        if (!music.islandWaiting || music.islandCued)
            return;
        music.islandCued = true;
        GameLog::InfoBounded<64>("Audio", "[BattleMusic] IslandCue t=%.2f", HIKARI::Time::Now());
    });
}

void BattleMusic::OnStart() {
    islandPlaying = false;
    islandWaiting = false;
    islandCued = false;
    playingStage = 0;
    pendingStage = 0;
    waitSeconds = 0.0f;
    sawCinematic = false;
    fadedOut = false;
    cueRequested = false;
    outSeconds = -1.0f;
    staleState = HIKARI::Params::GetInt(kFightStateVariable, -1);
    fightSeen = staleState < 0 || staleState == static_cast<int>(FlowPhase::Waiting);
    busySeconds = 0.0f;
    ended = false;
    Preload(stageOneMusic, 1);
    Preload(stageTwoMusic, 2);
    Preload(stageThreeMusic, 3);
    musicHandle = {};
    fadingHandle = {};
    fadeTotal = 0.0f;
    fadeElapsed = 0.0f;
    // 空島の曲は最初の Update で上げる（開幕の演出がある時は「Music」まで待つ）。途中で上げても画が止まらないよう、
    // 画が覆われている今のうちに読み込んでおく。
    Preload(islandMusic, 0);
    islandWaiting = islandMusic.IsSet();
}

void BattleMusic::Update(float) {
    // 曲の移りはエンジンが実時間で進めるので、待ちも実時間で数える（スロー・止めの間も進む）。勝ち負けの後も、消えきるまで
    // 音量を下げる。
    const float real = std::max(0.0f, HIKARI::Time::Unscaled());
    StepFade(*this, real);
    if (ended)
        return;
    // 空島の曲：開幕の演出を待つ間は上げず、演出の「Music」（着地の後）か、演出が無い・済んだ・飛ばした所で上げる。
    if (islandWaiting && (islandCued || !OpeningHolds()))
        StartIsland(*this);
    busySeconds = std::max(0.0f, busySeconds - real);
    const int stateValue = HIKARI::Params::GetInt(kFightStateVariable, 0);
    // 前の場面の値が残っている間（この場面の流れがまだ値を出していない間）は読まない（場面の始めの tick で出す）。
    if (!fightSeen) {
        if (stateValue == staleState)
            return;
        fightSeen = true;
    }
    const auto state = static_cast<FlowPhase>(stateValue);
    if (state == FlowPhase::Lost || state == FlowPhase::Won) {
        // 上がっている最中に消すと、一度大きくなってから消えるので、上がりきるのを待つ。
        if (busySeconds <= 0.0f)
            End(*this, state == FlowPhase::Won);
        return;
    }
    if (state != FlowPhase::Fighting)
        return;
    // 演出の「MusicOut」：前の曲を消し始める（上がっている最中なら、上がりきってから）。
    if (outSeconds >= 0.0f && busySeconds <= 0.0f)
        FadeOutRequested(*this);
    const int stage = std::clamp(HIKARI::Params::GetInt(kFightStageVariable, 1), 1, 3);
    const int current = pendingStage > 0 ? pendingStage : playingStage;
    if (stage != current)
        BeginStage(*this, stage);
    if (pendingStage <= 0)
        return;
    waitSeconds += real;
    const bool cinematic = HIKARI::Params::GetFloat(kBossCinematicVariable, 0.0f) >= 0.5f;
    if (cinematic)
        sawCinematic = true;
    // 演出が始まった：前の曲を流し続ける。showKeepsMusic を切った時だけ、前の曲を消し始める（上がっている最中なら、
    // 上がりきってから）。
    if (!showKeepsMusic && sawCinematic && !fadedOut && busySeconds <= 0.0f)
        FadeOut(*this);
    // 合図：演出の「Music」。演出が「Music」の前に終わった（飛ばした）時、演出が始まらなかった時は、すぐ上げる。
    const bool ready =
        cueRequested || (sawCinematic && !cinematic) || (!sawCinematic && waitSeconds >= kShowWaitSeconds);
    // 前の移り（消える・上がる）が終わるまでは頼まない（移っている最中に次を頼むと、前の曲がぶつ切りになる）。
    if (ready && busySeconds <= 0.0f)
        Start(*this);
}

void BattleMusic::OnDestroy() {
    // 消している途中の曲は、この部品が音量を下げられなくなるので止める。
    FinishFade(*this);
    if (Playing(*this) && !ended)
        HIKARI::Audio::StopMusic(leaveFadeSeconds);
}

} // namespace Project_TD2_2
