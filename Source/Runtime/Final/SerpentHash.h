#pragma once

#include <cmath>
#include <cstdint>

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2 {

// 種から決まる乱数。大蛇の見た目（雷の折れ曲がり・しぶきの向き）を、同じ種なら毎フレーム同じ形に保つために使う。
namespace SerpentHash {

inline uint32_t Mix(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9e3779b9u ^ (b + 0x85ebca6bu + (a << 6u) + (a >> 2u));
    h ^= h >> 15u;
    h *= 0x2c1b3c6du;
    h ^= h >> 12u;
    h *= 0x297a2d39u;
    h ^= h >> 15u;
    return h;
}

// 0〜1。
inline float Unit(uint32_t hash) { return static_cast<float>(hash >> 8u) / 16777216.0f; }
// −1〜1。
inline float Signed(uint32_t hash) { return Unit(hash) * 2.0f - 1.0f; }

// 種から決まる、ほぼ一様な単位の向き。
inline HIKARI::GameProjectFloat3 Direction(uint32_t seed) {
    const float z = Signed(Mix(seed, 1u));
    const float angle = Unit(Mix(seed, 2u)) * 2.0f * 3.14159265f;
    const float flat = std::sqrt(std::fmax(1.0f - z * z, 0.0f));
    return {flat * std::cos(angle), z, flat * std::sin(angle)};
}

} // namespace SerpentHash
} // namespace Project_TD2_2
