#pragma once

#include <cstddef>
#include <cstdint>

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2 {

// 物理の当たりを持たない的（黒い煙の大蛇の頭・胴など）を、ひょうたんの弾に当てるための球の集まり。的の持ち主が
// 固定 tick ごとに球を出し直し、弾は通り道でそれを調べて、当たりを持ち主の受け箱へ入れる。持ち主は自分の tick に
// 受け箱を読む（弾と持ち主の tick の順はどちらでもよい）。
namespace ShotTargets {

enum class Part : uint8_t { Head, Body };

// 持ち主 1 つが出せる球の数の上限。
inline constexpr size_t kSphereCapacity = 64;

struct Sphere {
    HIKARI::GameProjectFloat3 center{};
    float radius = 0.0f;
    Part part = Part::Body;
};

// 当たり：持ち主（物体の手綱の値）、部位、通り道の始めから当たった所までの長さ (m)。
struct Hit {
    uint64_t owner = 0;
    Part part = Part::Body;
    float distance = 0.0f;
};

// 受け箱：前に読んでから入った当たり（部位ごとの数と、弾の威力の合計）。
struct Received {
    int headHits = 0;
    int bodyHits = 0;
    float headDamage = 0.0f;
    float bodyDamage = 0.0f;
    // 最後に当たった弾の進む向きと、強い弾（押して最初の 1 発・火弾）が混じっていたか。
    HIKARI::GameProjectFloat3 lastDirection{};
    bool strong = false;
    // 最後に当たった所（世界）と、火を吸った弾（火弾）が混じっていたか。
    HIKARI::GameProjectFloat3 lastAt{};
    bool fire = false;
};

// 持ち主の球を出し直す（固定 tick ごと。tick はその固定 tick）。
void Publish(uint64_t owner, uint64_t tick, const Sphere* spheres, size_t count);
// 持ち主の球を引っ込め、受け箱も空にする。
void Withdraw(uint64_t owner);
// start から direction（長さ 1）へ maxDistance 進む半径 radius の弾が、いちばん先に触れる的。tick より古い球
// （2 tick を超えて出し直されていない物）は見ない。
bool Sweep(HIKARI::GameProjectFloat3 start, HIKARI::GameProjectFloat3 direction, float maxDistance, float radius,
           uint64_t tick, Hit& out);
// 当たりを持ち主の受け箱へ入れる（at は当たった所、fire は火弾か）。
void Report(const Hit& hit, float damage, HIKARI::GameProjectFloat3 direction, bool strong, HIKARI::GameProjectFloat3 at,
            bool fire);
// 受け箱を読んで空にする。
Received Take(uint64_t owner);
// 全部消す（世界を離れた時）。
void Clear();

} // namespace ShotTargets
} // namespace Project_TD2_2
