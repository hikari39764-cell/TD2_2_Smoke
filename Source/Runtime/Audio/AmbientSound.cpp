#include "AmbientSound.h"

#include <algorithm>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/AudioView.h"
#include "ShowSoundDuck.h"
#include "../Common/GameLog.h"
#include "../Flow/FlowComponent.h"

namespace Project_TD2_2 {
namespace {

HIKARI::AudioView Audio() { return HIKARI::Extend::CurrentWorld().GetAudio(); }

HIKARI::GameProjectAudioPlaybackHandle PlaybackOf(const AmbientSound& sound) {
    return HIKARI::GameProjectAudioPlaybackHandle{sound.playback};
}

// level を target へ、seconds で 0〜1 を動く速さで寄せる（seconds が 0 なら一度に）。
float Approach(float level, float target, float seconds, float dt) {
    if (seconds <= 0.0f)
        return target;
    const float step = dt / seconds;
    return target > level ? std::min(target, level + step) : std::max(target, level - step);
}

} // namespace

void AmbientSound::OnStart() {
    playback = 0;
    level = 0.0f;
    ending = false;
    staleState = HIKARI::Params::GetInt(kFightStateVariable, -1);
    fightSeen = staleState < 0 || staleState == static_cast<int>(FlowPhase::Waiting);
    if (soundPath.empty())
        return;
    const HIKARI::AudioView audio = Audio();
    const HIKARI::GameProjectAudioSoundHandle loaded = audio.Load(soundPath);
    if (!loaded.IsValid()) {
        GameLog::WarnBounded<256>("Audio", "[AmbientSound] 音を読めません：%s", soundPath.c_str());
        return;
    }
    // 繰り返しで、音量 0 から上げる（Update が毎フレーム音量を出す）。
    playback = audio.Play(loaded, HIKARI::GameProjectAudioBus::Se, 1u, 0.0f).value;
    if (playback == 0)
        GameLog::WarnBounded<256>("Audio", "[AmbientSound] 音を流せません：%s", soundPath.c_str());
    else
        GameLog::InfoBounded<256>("Audio", "[AmbientSound] Play %s t=%.2f", soundPath.c_str(), HIKARI::Time::Now());
}

void AmbientSound::Update(float) {
    if (playback == 0)
        return;
    // 曲と同じく実時間で上げ下げする（スロー・止めの間も進む）。
    const float real = std::max(0.0f, HIKARI::Time::Unscaled());
    const int state = HIKARI::Params::GetInt(kFightStateVariable, 0);
    // 前の場面の値が残っている間（この場面の流れがまだ値を出していない間）は、勝ち負けを読まない。
    if (!fightSeen && state != staleState)
        fightSeen = true;
    if (fightSeen && !ending &&
        (state == static_cast<int>(FlowPhase::Lost) || state == static_cast<int>(FlowPhase::Won))) {
        ending = true;
        GameLog::InfoBounded<64>("Audio", "[AmbientSound] End t=%.2f", HIKARI::Time::Now());
    }
    const float target = ending ? 0.0f : 1.0f;
    const float next = Approach(level, target, ending ? endFadeSeconds : fadeInSeconds, real);
    const HIKARI::AudioView audio = Audio();
    if (ending && next <= 0.0f) {
        audio.Stop(PlaybackOf(*this));
        playback = 0;
        level = 0.0f;
        return;
    }
    level = next;
    // 演出が下げている間は、その割合を掛ける（演出の資産のイベント区間「Duck.Ambient」。ShowSoundDuck）。
    const float duck = std::clamp(HIKARI::Params::GetFloat(ShowSoundDuck::kAmbientVariable, 1.0f), 0.0f, 1.0f);
    audio.SetVolume(PlaybackOf(*this), level * std::max(0.0f, volume) * duck);
}

void AmbientSound::OnDestroy() {
    if (playback != 0)
        Audio().Stop(PlaybackOf(*this));
    playback = 0;
}

} // namespace Project_TD2_2
