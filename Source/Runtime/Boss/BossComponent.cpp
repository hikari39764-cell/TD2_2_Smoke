#include "BossComponent.h"

namespace Project_TD2_2 {

void Boss::Update(float) {
    if (!HIKARI::Scene::IsPlaying())
        return;
    // HUD などが読めるよう、HP・最大 HP・条を出すか・演出の間か・名前を出すか・フェーズ・フェーズの秒を、ゲーム全体の値（Params）
    // へ毎フレーム書く。
    // 第 3 段階の島の上の戦いの間は、条に大蛇の HP を出す。
    const bool replaced = barMaxHealth > 0.0f;
    HIKARI::Params::Set(kBossHealthVariable, replaced ? barHealth : shownHealth);
    HIKARI::Params::Set(kBossMaxHealthVariable, replaced ? barMaxHealth : shownMaxHealth);
    HIKARI::Params::Set(kBossBarShownVariable, shownBar);
    HIKARI::Params::Set(kBossCinematicVariable, shownCinematic);
    HIKARI::Params::Set(kBossNameShownVariable, shownName);
    HIKARI::Params::Set(kBossPhaseVariable, shownPhase);
    HIKARI::Params::Set(kBossPhaseSecondsVariable, replaced ? barSeconds : shownPhaseSeconds);
}

} // namespace Project_TD2_2
