#include "GameSound.h"

#include "ComponentLookup.h"
#include "../Flow/FlowCutscene.h"

#include <algorithm>
#include <array>
#include <chrono>

namespace Project_TD2_2 {
namespace {

// プレイヤーを止めて流す演出の間（登場・形態の変わり目・第 3 段階の入り・締め・開幕）は、戦いの効果音を鳴らさない。
// 演出の音は、演出の資産の音のトラックで鳴らす（演出の中で、ここの音と重ねない）。
bool Silenced() { return FlowCutscene::Playing(); }

struct Picked {
    const HIKARI::Sound* sound = nullptr;
    float volume = 0.0f;
    // 一度鳴らしたら、同じ音を次に鳴らすまでの間 (秒。0 なら kSameSoundGapSeconds だけ)。
    float gapSeconds = 0.0f;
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
    case Se::BossSwordSwing: return {&s.bossSwordSwing, s.bossSwordSwingVolume};
    case Se::BossSlashImpact: return {&s.bossSlashImpact, s.bossSlashImpactVolume};
    case Se::BossSmokeSlash: return {&s.bossSmokeSlash, s.bossSmokeSlashVolume};
    case Se::BossSmokeBurst: return {&s.bossSmokeBurst, s.bossSmokeBurstVolume};
    case Se::BossDash: return {&s.bossDash, s.bossDashVolume};
    case Se::BossArmorHit: return {&s.bossArmorHit, s.bossArmorHitVolume};
    case Se::BossMetalImpact: return {&s.bossMetalImpact, s.bossMetalImpactVolume};
    case Se::BossHeavyBodyfall: return {&s.bossHeavyBodyfall, s.bossHeavyBodyfallVolume};
    case Se::BossArmorFall: return {&s.bossArmorFall, s.bossArmorFallVolume};
    case Se::BossRoar: return {&s.bossRoar, s.bossRoarVolume};
    case Se::BossBreathDarkSmoke: return {&s.bossBreathDarkSmoke, s.bossBreathDarkSmokeVolume};
    case Se::BossElectricCharge: return {&s.bossElectricCharge, s.bossElectricChargeVolume};
    case Se::BossThunder: return {&s.bossThunder, s.bossThunderVolume};
    case Se::Lose: return {&s.lose, s.loseVolume};
    case Se::Win: return {&s.win, s.winVolume};
    case Se::PlayerWalk: return {&s.playerWalk, s.playerWalkVolume};
    case Se::PlayerRun:
        return s.playerRun.IsSet() ? Picked{&s.playerRun, s.playerRunVolume}
                                   : Picked{&s.playerWalk, s.playerWalkVolume};
    case Se::PlayerMinorHit:
        return s.playerMinorHit.IsSet() ? Picked{&s.playerMinorHit, s.playerMinorHitVolume}
                                        : Picked{&s.playerHit, s.playerHitVolume};
    case Se::GourdDryFire: return {&s.gourdDryFire, s.gourdDryFireVolume};
    case Se::PlayerFall: return {&s.playerFall, s.playerFallVolume};
    case Se::BossMoan: return {&s.bossMoan, s.bossMoanVolume, s.bossMoanGapSeconds};
    case Se::BossBombardmentShot: return {&s.bossBombardmentShot, s.bossBombardmentShotVolume};
    case Se::BossBombardmentImpact: return {&s.bossBombardmentImpact, s.bossBombardmentImpactVolume};
    case Se::BossFireballLargeFall: return {&s.bossFireballLargeFall, s.bossFireballLargeFallVolume};
    case Se::BossFireballLargeImpact:
        return s.bossFireballLargeImpact.IsSet() ? Picked{&s.bossFireballLargeImpact, s.bossFireballLargeImpactVolume}
                                                 : Picked{&s.bossSmokeBurst, s.bossSmokeBurstVolume};
    case Se::BossFireballMediumImpact: return {&s.bossFireballMediumImpact, s.bossFireballMediumImpactVolume};
    }
    return {};
}

// 同じ音をこれより短い間に重ねて鳴らさない（同じ瞬間に落ちる何本もの雷・同じ tick の何発もの当たりを 1 つにする）。
constexpr double kSameSoundGapSeconds = 0.03;
std::array<std::chrono::steady_clock::time_point, static_cast<size_t>(Se::Count)> lastPlayed{};

bool TooSoon(Se se, float gapSeconds) {
    const auto now = std::chrono::steady_clock::now();
    auto& last = lastPlayed[static_cast<size_t>(se)];
    if (last.time_since_epoch().count() != 0 && std::chrono::duration<double>(now - last).count() <
                                                    std::max(kSameSoundGapSeconds, static_cast<double>(gapSeconds)))
        return true;
    last = now;
    return false;
}

// 場面の最初の BattleSounds から se の音を選び、鳴らせるなら play を呼ぶ。checkGap なら、重ねない間も見る。
template <class PlayFn>
void PlayPicked(Se se, bool checkGap, PlayFn&& play) {
    bool done = false;
    ComponentLookup::ForEachGame<BattleSounds>([&](HIKARI::ObjectView, BattleSounds& sounds) {
        if (done)
            return;
        done = true;
        const Picked picked = Pick(sounds, se);
        if (picked.sound == nullptr || !picked.sound->IsSet() || picked.volume <= 0.0f)
            return;
        if (checkGap && TooSoon(se, picked.gapSeconds))
            return;
        play(*picked.sound, picked.volume);
    });
}

// 場面の最初の BattleSounds から se の音を選び、鳴らせるなら play を呼ぶ。
template <class PlayFn>
void PlayFirst(Se se, PlayFn&& play) {
    if (static_cast<size_t>(se) >= lastPlayed.size() || Silenced())
        return;
    PlayPicked(se, true, play);
}

struct HeldVoice {
    HIKARI::Audio::Handle handle{};
    Se se = Se::Count;
    bool active = false;
};
std::array<HeldVoice, static_cast<size_t>(GameSound::Hold::Count)> held{};

} // namespace

void GameSound::Keep(Hold hold, Se se, bool on) {
    if (static_cast<size_t>(hold) >= held.size())
        return;
    HeldVoice& voice = held[static_cast<size_t>(hold)];
    // 演出の間は、流している音も止める。
    if (Silenced())
        on = false;
    if (voice.active && (!on || voice.se != se)) {
        voice.handle.Stop();
        voice.active = false;
    }
    if (!on || (voice.active && voice.handle.IsPlaying()))
        return;
    voice.active = false;
    PlayPicked(se, false, [&](const HIKARI::Sound& sound, float volume) {
        voice.handle = HIKARI::Audio::Play(sound, volume);
        voice.se = se;
        voice.active = true;
    });
}

void GameSound::Play(Se se) {
    PlayFirst(se, [](const HIKARI::Sound& sound, float volume) { HIKARI::Audio::Play(sound, volume); });
}

void GameSound::PlayAt(Se se, HIKARI::Vec3 position) {
    PlayFirst(se, [&](const HIKARI::Sound& sound, float volume) { HIKARI::Audio::PlayAt(sound, position, volume); });
}

} // namespace Project_TD2_2
