#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/SequenceView.h"

// 演出（シーケンス）の差し替え口へ、場面の物体を結び付ける小さな関数。
namespace Project_TD2_2::SequenceBinding {

// 差し替え口 slot に物体 object を足す。物体が無い・枠が一杯なら何もしない。
template <size_t N>
void AddBinding(std::array<HIKARI::GameProjectSequenceBinding, N>& out, uint32_t& count, const char* slot,
                HIKARI::GameProjectObjectHandle object) {
    if (object.value == 0u || count >= out.size())
        return;
    HIKARI::GameProjectSequenceBinding& binding = out[count++];
    binding = {};
    std::strncpy(binding.slotName, slot, sizeof(binding.slotName) - 1);
    binding.object = object;
}

// 生きている Entity の物体の手綱。消えている・物体が無ければ空。
inline HIKARI::GameProjectObjectHandle HandleOf(const HIKARI::Entity& entity) {
    if (!entity.IsAlive())
        return {};
    const HIKARI::ObjectView object = HIKARI::Extend::ObjectOf(entity);
    return object.IsValid() ? object.GetHandle() : HIKARI::GameProjectObjectHandle{};
}

} // namespace Project_TD2_2::SequenceBinding
