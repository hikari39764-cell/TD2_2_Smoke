#pragma once

#include "../Boss/BossVfx.h"

namespace Project_TD2_2::BossBodyVfx {

inline HIKARI::GameProjectVfxPlaybackHandle StartOneShot(
    HIKARI::WorldView& world, const HIKARI::GameProjectVfxAssetReference& asset,
    const HIKARI::GameProjectTransform& placement, const HIKARI::GameProjectVfxParameterOverrides& parameters = {}) {
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = asset;
    play.transform = placement;
    play.loopMode = HIKARI::GameProjectVfxLoopMode::OneShot;
    play.parameters = parameters;
    return BossVfx::Start(world, play);
}

} // namespace Project_TD2_2::BossBodyVfx
