#include "ShowSoundDuck.h"

#include <algorithm>
#include <charconv>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Game.h"
#include "HIKARI/Project/AudioView.h"

namespace Project_TD2_2::ShowSoundDuck {
namespace {

// イベント区間の名前の頭（演出の資産の側の約束）。
constexpr std::string_view kMusicPrefix = "Duck.Music:";
constexpr std::string_view kAmbientPrefix = "Duck.Ambient:";
// 名前に入り・戻りの秒が無い時の秒。
constexpr float kDefaultInSeconds = 0.1f;
constexpr float kDefaultOutSeconds = 0.5f;
// 区間の外へ急に出た時（飛ばした・演出が止まった）に、元へ戻る速さ (dB/秒。-20 dB から約 0.3 秒)。
constexpr float kReleaseDbPerSecond = 60.0f;
// これより浅い下げは、下げていないと見なす (dB)。
constexpr float kQuietDb = -0.01f;

// いま出している下げ (dB)。音の系統はゲーム全体で 1 つなので、ここも 1 つ。
float g_musicDb = 0.0f;
float g_ambientDb = 0.0f;
// 曲の系統の音量を下げている（元へ戻すまで true）。コードを読み直した直後は、前に下げたままかもしれないので true。
bool g_musicTouched = true;
// このフレームに受けた求め（2 か所目の Apply は、これと深い方を取る）。
uint64_t g_frame = ~0ull;
Request g_frameRequest{};

// 「a:b:c」を前から 3 つまで読む（読めない所は、渡された値のまま）。
void ReadValues(std::string_view text, float (&values)[3]) {
    for (float& value : values) {
        const size_t split = text.find(':');
        const std::string_view part = text.substr(0, split);
        (void)std::from_chars(part.data(), part.data() + part.size(), value);
        if (split == std::string_view::npos)
            return;
        text = text.substr(split + 1);
    }
}

// 0〜1：x 秒が seconds 秒のうちどこまで来たか（seconds が 0 なら、すぐ 1）。
float Ramp(float x, float seconds) { return seconds <= 0.0f ? 1.0f : std::clamp(x / seconds, 0.0f, 1.0f); }

float GainOf(float db) { return std::pow(10.0f, db / 20.0f); }

// 下げを目標へ寄せる：深くなる時はすぐ（区間の入りが形を決める）、浅くなる時は kReleaseDbPerSecond の速さで。
float Follow(float current, float target, float seconds) {
    if (target <= current)
        return target;
    return std::min(target, current + kReleaseDbPerSecond * std::max(0.0f, seconds));
}

void SetMusicBus(float db) {
    (void)HIKARI::Extend::CurrentWorld().GetAudio().SetBusVolume(HIKARI::GameProjectAudioBus::Bgm, GainOf(db));
}

} // namespace

void Add(Request& request, std::string_view name, float startSeconds, float durationSeconds, float t) {
    float* slot = nullptr;
    std::string_view rest;
    if (name.rfind(kMusicPrefix, 0) == 0) {
        slot = &request.musicDb;
        rest = name.substr(kMusicPrefix.size());
    } else if (name.rfind(kAmbientPrefix, 0) == 0) {
        slot = &request.ambientDb;
        rest = name.substr(kAmbientPrefix.size());
    } else {
        return;
    }
    const float local = t - startSeconds;
    if (local < 0.0f || local > durationSeconds)
        return;
    float values[3] = {0.0f, kDefaultInSeconds, kDefaultOutSeconds};
    ReadValues(rest, values);
    const float weight = std::min(Ramp(local, values[1]), Ramp(durationSeconds - local, values[2]));
    *slot = std::min(*slot, std::min(0.0f, values[0]) * weight);
}

void Apply(const Request& request) {
    const uint64_t frame = HIKARI::Time::Frame();
    Request merged = request;
    float real = std::max(0.0f, HIKARI::Time::Unscaled());
    if (frame == g_frame) {
        merged.musicDb = std::min(merged.musicDb, g_frameRequest.musicDb);
        merged.ambientDb = std::min(merged.ambientDb, g_frameRequest.ambientDb);
        real = 0.0f;
    }
    g_frame = frame;
    g_frameRequest = merged;
    g_musicDb = Follow(g_musicDb, merged.musicDb, real);
    g_ambientDb = Follow(g_ambientDb, merged.ambientDb, real);
    if (g_musicDb < kQuietDb || g_musicTouched) {
        SetMusicBus(g_musicDb);
        g_musicTouched = g_musicDb < kQuietDb;
    }
    HIKARI::Params::Set(kAmbientVariable, GainOf(g_ambientDb));
}

void Release() {
    g_musicDb = g_ambientDb = 0.0f;
    g_frameRequest = {};
    if (g_musicTouched)
        SetMusicBus(0.0f);
    g_musicTouched = false;
}

} // namespace Project_TD2_2::ShowSoundDuck
