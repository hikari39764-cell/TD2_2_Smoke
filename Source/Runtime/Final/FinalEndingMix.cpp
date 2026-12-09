#include "FinalEndingMix.h"

#include <algorithm>

#include "HIKARI/Game.h"
#include "../Audio/MusicFadeOut.h"
#include "../Common/GameLog.h"
#include "FinalEndingComponent.h"

namespace Project_TD2_2::FinalEndingMix {
namespace {

HIKARI::Audio::Handle g_handle{};
float g_volume = 1.0f;
// 消している長さと、消し始めてからの秒（0 以下は消していない）。
float g_fadeTotal = 0.0f;
float g_fadeElapsed = 0.0f;

void StopNow() {
    g_handle.Stop();
    g_handle = {};
    g_fadeTotal = 0.0f;
}

} // namespace

void Begin(const FinalEnding& ending) {
    if (!ending.endingMixSound.IsSet())
        return;
    StopNow();
    g_volume = std::clamp(ending.endingMixVolume, 0.0f, 1.0f);
    g_handle = HIKARI::Audio::Play(ending.endingMixSound, g_volume);
    if (!g_handle.IsPlaying()) {
        GameLog::Warn("Audio", "[FinalEndingMix] 締めの音を流せません");
        return;
    }
    MusicFadeOut::Begin(ending.endingMusicFadeSeconds);
    GameLog::InfoBounded<64>("Audio", "[FinalEndingMix] Begin t=%.2f", HIKARI::Time::Now());
}

void Stop(float seconds) {
    if (!g_handle.IsPlaying() || g_fadeTotal > 0.0f)
        return;
    if (seconds <= 0.0f) {
        StopNow();
        return;
    }
    g_fadeTotal = seconds;
    g_fadeElapsed = 0.0f;
    GameLog::InfoBounded<64>("Audio", "[FinalEndingMix] Stop t=%.2f fade=%.2f", HIKARI::Time::Now(),
                             static_cast<double>(seconds));
}

void Step(float seconds) {
    if (g_fadeTotal <= 0.0f)
        return;
    g_fadeElapsed += std::max(0.0f, seconds);
    const float left = 1.0f - std::clamp(g_fadeElapsed / g_fadeTotal, 0.0f, 1.0f);
    if (left <= 0.0f) {
        StopNow();
        return;
    }
    g_handle.SetVolume(g_volume * left * left);
}

bool Playing() { return g_handle.IsPlaying(); }

void Release() { StopNow(); }

} // namespace Project_TD2_2::FinalEndingMix
