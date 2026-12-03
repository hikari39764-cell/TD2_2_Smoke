#pragma once

#include <cstdint>

#include "HIKARI/Project/FluidTypes.h"
#include "HIKARI/Project/FluidView.h"
#include "HIKARI/Project/WorldView.h"
#include "VectorMath.h"

// 場の流体（FluidView）へ、力・衝撃を 1 つ送る時の決まった書き方。
namespace Project_TD2_2::FluidSubmit {

// 球の範囲（半径 radius。中心で最も強く、半径で 0）で direction へ押す力（Force）か衝撃（Impulse）。
// direction が 0 なら中心から外へ広がる。channels は届ける通り道（FluidChannels。0 は場の霧）。
inline HIKARI::GameProjectFluidInteraction Push(HIKARI::GameProjectFluidInteractionKind kind, VectorMath::Vec3 position,
                                                float radius, VectorMath::Vec3 direction, float strength,
                                                uint32_t channels = 0u) {
    HIKARI::GameProjectFluidInteraction push{};
    push.kind = kind;
    push.position = position;
    push.extents = {radius, 0.0f, 0.0f};
    push.direction = direction;
    push.strength = strength;
    push.channels = channels;
    return push;
}

// owner の instance 番の送り物として送る（同じ番号は前の tick の物を置き換える）。断られたら accepted を false にする
// （一度でも断られたら、その tick の記録は false のまま。部品の fluidAccepted に使う）。
inline void Send(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle owner, uint64_t instance,
                 const HIKARI::GameProjectFluidInteraction& interaction, bool& accepted) {
    accepted = world.GetFluid().Submit(owner, instance, interaction).Accepted() && accepted;
}

} // namespace Project_TD2_2::FluidSubmit
