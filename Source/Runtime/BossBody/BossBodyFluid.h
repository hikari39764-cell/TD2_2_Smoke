#pragma once

#include <algorithm>
#include <cstdint>

#include "HIKARI/Project/WorldView.h"
#include "../Boss/BossComponent.h"
#include "../Common/FluidChannels.h"
#include "../Common/FluidSubmit.h"

// 体に付く効果が、胴の煙の域などへ燃料・煙・衝撃を 1 つ入れる時の決まった書き方。
namespace Project_TD2_2::BossBodyFluid {

inline HIKARI::GameProjectFluidInteraction Interaction(HIKARI::GameProjectFluidInteractionKind kind,
                                                       HIKARI::GameProjectFloat3 at, HIKARI::GameProjectFloat3 extents,
                                                       HIKARI::GameProjectFloat3 velocity, float strength,
                                                       float absorption, uint32_t channels) {
    auto interaction = FluidSubmit::Push(kind, at, extents.x, velocity, strength, channels);
    interaction.extents = extents;
    interaction.absorption = absorption;
    return interaction;
}

inline void Submit(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, uint64_t id,
                   HIKARI::GameProjectFluidInteractionKind kind, HIKARI::GameProjectFloat3 at,
                   HIKARI::GameProjectFloat3 velocity, float strength, float radius, float heat,
                   uint32_t channels = FluidChannels::kBodyFire) {
    const auto emit = Interaction(kind, at, {std::max(0.02f, radius), heat, 0.0f}, velocity,
                                  std::min(10000.0f, strength), 0.0f, channels);
    FluidSubmit::Send(world, object.GetHandle(), id, emit, boss.fluidAccepted);
}

inline void Inject(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, uint64_t id,
                   HIKARI::GameProjectFluidInteractionKind kind, HIKARI::GameProjectFloat3 at,
                   HIKARI::GameProjectFloat3 velocity, float strength, float radius, float heat,
                   uint32_t channels = FluidChannels::kBodyFire) {
    if (strength > 0.0f)
        Submit(world, object, boss, id, kind, at, velocity, strength, radius, heat, channels);
}

} // namespace Project_TD2_2::BossBodyFluid
