#include "FlowCutscene.h"

#include "HIKARI/Game.h"
#include "../Boss/BossIntro.h"
#include "../Boss/BossPhaseShift.h"
#include "../Final/FinalEndingRules.h"
#include "../Final/FinalPhaseRules.h"
#include "../Opening/OpeningRules.h"

namespace Project_TD2_2 {

bool FlowCutscene::Playing() {
    bool playing = false;
    HIKARI::ForEach<BossIntro>(
        [&](HIKARI::Entity, BossIntro& intro) { playing = playing || BossIntroRules::Cinematic(&intro); });
    HIKARI::ForEach<BossPhaseShift>(
        [&](HIKARI::Entity, BossPhaseShift& shift) { playing = playing || BossPhaseShiftRules::Cinematic(&shift); });
    HIKARI::ForEach<FinalPhase>(
        [&](HIKARI::Entity, FinalPhase& final) { playing = playing || FinalPhaseRules::HoldsPlayer(&final); });
    HIKARI::ForEach<FinalEnding>(
        [&](HIKARI::Entity, FinalEnding& ending) { playing = playing || FinalEndingRules::HoldsPlayer(&ending); });
    HIKARI::ForEach<Opening>(
        [&](HIKARI::Entity, Opening& opening) { playing = playing || OpeningRules::HoldsPlayer(opening); });
    return playing;
}

} // namespace Project_TD2_2
