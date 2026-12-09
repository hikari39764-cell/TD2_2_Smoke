#include "UiSounds.h"

#include "../Common/ComponentLookup.h"

namespace Project_TD2_2 {
namespace {

// 場面の最初の UiSounds の音を 1 度鳴らす。
template <class Pick>
void PlayFirst(Pick&& pick) {
    bool played = false;
    ComponentLookup::ForEachGame<UiSounds>([&](HIKARI::ObjectView, UiSounds& sounds) {
        if (played)
            return;
        played = true;
        float volume = 1.0f;
        const HIKARI::Sound& sound = pick(sounds, volume);
        if (sound.IsSet() && volume > 0.0f)
            HIKARI::Audio::Play(sound, volume);
    });
}

} // namespace

void UiSound::Select() {
    PlayFirst([](const UiSounds& sounds, float& volume) -> const HIKARI::Sound& {
        volume = sounds.selectVolume;
        return sounds.selectSound;
    });
}

void UiSound::Cancel() {
    PlayFirst([](const UiSounds& sounds, float& volume) -> const HIKARI::Sound& {
        if (!sounds.cancelSound.IsSet()) {
            volume = sounds.submitVolume;
            return sounds.submitSound;
        }
        volume = sounds.cancelVolume;
        return sounds.cancelSound;
    });
}

void UiSound::Submit() {
    PlayFirst([](const UiSounds& sounds, float& volume) -> const HIKARI::Sound& {
        volume = sounds.submitVolume;
        return sounds.submitSound;
    });
}

} // namespace Project_TD2_2
