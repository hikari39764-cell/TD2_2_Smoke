#include "BattleMusic.h"

#include <algorithm>
#include <chrono>
#include <cstring>

#include "../Boss/BossParams.h"
#include "../Common/GameLog.h"
#include "../Flow/FlowComponent.h"

namespace Project_TD2_2 {
namespace {

// 段が始まってから、その段の演出が始まるのを待つ実時間 (秒)。過ぎても演出が始まらなければ（やり直しで演出の無い段から
// 始めた・演出を切った）、すぐ曲を入れ替える。
constexpr float kShowWaitSeconds = 1.0f;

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

// 曲を消す・上げるを頼む。エンジンの曲の移りは、移っている最中に次を頼むと前の曲をぶつ切りにするので、頼んだ移りが
// 終わるまで（busySeconds）次を頼まない。
void Stop(BattleMusic& music, float fadeSeconds) {
    HIKARI::Audio::StopMusic(fadeSeconds);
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
    music.islandPlaying = false;
    music.playingStage = stage;
    if (!HIKARI::Audio::PlayMusic(StageMusic(music, stage), fade).IsPlaying())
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
    music.ended = true;
    GameLog::InfoBounded<64>("Audio", "[BattleMusic] Stop %s", won ? "Won" : "Lost");
}

} // namespace

void CueBattleMusic() {
    HIKARI::ForEach<BattleMusic>([](HIKARI::Entity, BattleMusic& music) {
        if (music.pendingStage <= 0 || music.cueRequested)
            return;
        music.cueRequested = true;
        GameLog::InfoBounded<64>("Audio", "[BattleMusic] Cue stage=%d t=%.2f", music.pendingStage, HIKARI::Time::Now());
    });
}

void BattleMusic::OnStart() {
    islandPlaying = false;
    playingStage = 0;
    pendingStage = 0;
    waitSeconds = 0.0f;
    sawCinematic = false;
    fadedOut = false;
    cueRequested = false;
    staleState = HIKARI::Params::GetInt(kFightStateVariable, -1);
    fightSeen = staleState < 0 || staleState == static_cast<int>(FlowPhase::Waiting);
    busySeconds = 0.0f;
    ended = false;
    Preload(stageOneMusic, 1);
    Preload(stageTwoMusic, 2);
    Preload(stageThreeMusic, 3);
    if (!islandMusic.IsSet())
        return;
    if (!HIKARI::Audio::PlayMusic(islandMusic, islandFadeSeconds).IsPlaying()) {
        GameLog::Warn("Audio", "[BattleMusic] 空島の曲を流せません");
        return;
    }
    islandPlaying = true;
    busySeconds = std::max(0.0f, islandFadeSeconds);
    GameLog::InfoBounded<64>("Audio", "[BattleMusic] Island t=%.2f", HIKARI::Time::Now());
}

void BattleMusic::Update(float) {
    if (ended)
        return;
    // 曲の移りはエンジンが実時間で進めるので、待ちも実時間で数える（スロー・止めの間も進む）。
    const float real = std::max(0.0f, HIKARI::Time::Unscaled());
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
    if (Playing(*this) && !ended)
        HIKARI::Audio::StopMusic(leaveFadeSeconds);
}

} // namespace Project_TD2_2
