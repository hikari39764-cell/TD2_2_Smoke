#include "MusicFadeOut.h"

#include <algorithm>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Game.h"
#include "HIKARI/Project/AudioView.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2::MusicFadeOut {
namespace {

// 消している長さと、消し始めてからの秒（0 以下は消していない）。
float g_total = 0.0f;
float g_elapsed = 0.0f;
// 消し始めた時の音量（消している途中から消し直した時は、その時の音量から下げる）。
float g_from = 1.0f;
float g_gain = 1.0f;

void SetBus(float gain) {
    g_gain = gain;
    (void)HIKARI::Extend::CurrentWorld().GetAudio().SetBusVolume(HIKARI::GameProjectAudioBus::Bgm, gain);
}

void StopNow() {
    HIKARI::Audio::StopMusic(0.0f);
    g_total = 0.0f;
    SetBus(1.0f);
    GameLog::InfoBounded<64>("Audio", "[MusicFadeOut] Stop t=%.2f", HIKARI::Time::Now());
}

} // namespace

void Begin(float seconds) {
    if (seconds <= 0.0f) {
        StopNow();
        return;
    }
    g_from = g_total > 0.0f ? g_gain : 1.0f;
    g_total = seconds;
    g_elapsed = 0.0f;
    GameLog::InfoBounded<64>("Audio", "[MusicFadeOut] Begin t=%.2f fade=%.2f", HIKARI::Time::Now(),
                             static_cast<double>(seconds));
}

void Step(float seconds) {
    if (g_total <= 0.0f)
        return;
    g_elapsed += std::max(0.0f, seconds);
    const float left = 1.0f - std::clamp(g_elapsed / g_total, 0.0f, 1.0f);
    if (left <= 0.0f) {
        StopNow();
        return;
    }
    // 残りの割合の 2 乗（初めはゆっくり、終わりは聞こえないほど小さくなってから止まる）。
    SetBus(g_from * left * left);
}

void Finish() {
    if (g_total > 0.0f)
        StopNow();
}

void Release() {
    if (g_total <= 0.0f)
        return;
    g_total = 0.0f;
    SetBus(1.0f);
}

} // namespace Project_TD2_2::MusicFadeOut
