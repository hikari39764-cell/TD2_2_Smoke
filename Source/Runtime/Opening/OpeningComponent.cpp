#include "OpeningComponent.h"

#include "../Common/GameLog.h"
#include "../Common/SessionMemory.h"

namespace Project_TD2_2 {

void Opening::OnStart() {
    state = {};
    if (!HIKARI::Scene::IsPlaying())
        return;
    SessionMemory* memory = CurrentSessionMemory();
    // タイトルの「はじめる」の頼みは、この場面で 1 度だけ読む（流さなくても消す）。
    const bool fromTitle = memory != nullptr && memory->openingPending;
    if (memory != nullptr)
        memory->openingPending = false;
    const bool seen = memory != nullptr && memory->openingSeen;
    const bool resumed = memory != nullptr && (memory->tutorialDone || !memory->crossedStage.empty());
    if (!(fromTitle || playWithoutTitle) || seen || resumed) {
        GameLog::InfoBounded<160>("Flow", "OpeningSkipped title=%d direct=%d seen=%d resumed=%d",
                                  static_cast<int>(fromTitle), static_cast<int>(playWithoutTitle),
                                  static_cast<int>(seen), static_cast<int>(resumed));
        return;
    }
    if (memory != nullptr)
        memory->openingSeen = true;
    state.pending = true;
    GameLog::InfoBounded<120>("Flow", "OpeningPending title=%d", static_cast<int>(fromTitle));
}

} // namespace Project_TD2_2
