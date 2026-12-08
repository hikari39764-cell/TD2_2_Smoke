#include "BattleMusic.h"

#include <algorithm>

#include "../Common/GameLog.h"
#include "../Flow/FlowComponent.h"

namespace Project_TD2_2 {
namespace {

const HIKARI::Sound& StageMusic(const BattleMusic& music, int stage) {
    if (stage >= 3)
        return music.stageThreeMusic;
    if (stage == 2)
        return music.stageTwoMusic;
    return music.stageOneMusic;
}

} // namespace

void BattleMusic::OnStart() {
    playingStage = 0;
    ended = false;
}

void BattleMusic::Update(float) {
    if (ended)
        return;
    const auto state = static_cast<FlowPhase>(HIKARI::Params::GetInt(kFightStateVariable, 0));
    if (state == FlowPhase::Lost || state == FlowPhase::Won) {
        // 前の場面の値が残っている間（まだ流していない間）は、何もしない。
        if (playingStage <= 0)
            return;
        const bool won = state == FlowPhase::Won;
        HIKARI::Audio::StopMusic(won ? winFadeSeconds : loseFadeSeconds);
        ended = true;
        GameLog::InfoBounded<64>("Audio", "[BattleMusic] Stop %s", won ? "Won" : "Lost");
        return;
    }
    if (state != FlowPhase::Fighting)
        return;
    const int stage = std::clamp(HIKARI::Params::GetInt(kFightStageVariable, 1), 1, 3);
    if (stage == playingStage)
        return;
    const bool first = playingStage <= 0;
    playingStage = stage;
    // 曲が空の段は、前の曲を流し続ける。
    const HIKARI::Sound& sound = StageMusic(*this, stage);
    if (!sound.IsSet())
        return;
    if (!HIKARI::Audio::PlayMusic(sound, first ? startFadeSeconds : changeFadeSeconds).IsPlaying())
        GameLog::WarnBounded<64>("Audio", "[BattleMusic] 段 %d の曲を流せません", stage);
    GameLog::InfoBounded<64>("Audio", "[BattleMusic] Play stage=%d", stage);
}

void BattleMusic::OnDestroy() {
    if (playingStage > 0 && !ended)
        HIKARI::Audio::StopMusic(leaveFadeSeconds);
}

} // namespace Project_TD2_2
