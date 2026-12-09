#include "GameSound.h"

#include "ComponentLookup.h"

namespace Project_TD2_2 {
namespace {

struct Picked {
    const HIKARI::Sound* sound = nullptr;
    float volume = 0.0f;
};

Picked Pick(const BattleSounds& s, Se se) {
    switch (se) {
    case Se::PlayerDodge: return {&s.playerDodge, s.playerDodgeVolume};
    case Se::PlayerHit: return {&s.playerHit, s.playerHitVolume};
    case Se::PlayerDrink: return {&s.playerDrink, s.playerDrinkVolume};
    case Se::GourdChargeUp: return {&s.gourdChargeUp, s.gourdChargeUpVolume};
    case Se::GourdFire: return {&s.gourdFire, s.gourdFireVolume};
    case Se::GourdFireIgnite: return {&s.gourdFireIgnite, s.gourdFireIgniteVolume};
    case Se::GourdFireHit: return {&s.gourdFireHit, s.gourdFireHitVolume};
    case Se::GourdAbsorb: return {&s.gourdAbsorb, s.gourdAbsorbVolume};
    case Se::GourdCork: return {&s.gourdCork, s.gourdCorkVolume};
    }
    return {};
}

// 場面の最初の BattleSounds から se の音を選び、鳴らせるなら play を呼ぶ。
template <class PlayFn>
void PlayFirst(Se se, PlayFn&& play) {
    bool done = false;
    ComponentLookup::ForEachGame<BattleSounds>([&](HIKARI::ObjectView, BattleSounds& sounds) {
        if (done)
            return;
        done = true;
        const Picked picked = Pick(sounds, se);
        if (picked.sound != nullptr && picked.sound->IsSet() && picked.volume > 0.0f)
            play(*picked.sound, picked.volume);
    });
}

} // namespace

void GameSound::Play(Se se) {
    PlayFirst(se, [](const HIKARI::Sound& sound, float volume) { HIKARI::Audio::Play(sound, volume); });
}

void GameSound::PlayAt(Se se, HIKARI::Vec3 position) {
    PlayFirst(se, [&](const HIKARI::Sound& sound, float volume) { HIKARI::Audio::PlayAt(sound, position, volume); });
}

} // namespace Project_TD2_2
