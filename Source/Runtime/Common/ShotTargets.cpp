#include "ShotTargets.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "VectorMath.h"

namespace Project_TD2_2::ShotTargets {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 的の持ち主の数の上限（場面に大蛇は 1 匹。余裕を持たせる）。
constexpr size_t kOwnerCapacity = 4;
// 出し直されないまま、この tick を超えた球は見ない（持ち主が消えた・戦いが終わった）。
constexpr uint64_t kStaleTicks = 2;

struct Owner {
    uint64_t owner = 0;
    uint64_t tick = 0;
    std::array<Sphere, kSphereCapacity> spheres{};
    size_t count = 0;
    Received inbox{};
};

std::array<Owner, kOwnerCapacity> g_owners{};

Owner* Find(uint64_t owner) {
    for (Owner& slot : g_owners)
        if (slot.owner == owner && owner != 0)
            return &slot;
    return nullptr;
}

Owner* FindOrAdd(uint64_t owner) {
    if (Owner* found = Find(owner))
        return found;
    for (Owner& slot : g_owners)
        if (slot.owner == 0) {
            slot = {};
            slot.owner = owner;
            return &slot;
        }
    return nullptr;
}

bool Fresh(const Owner& slot, uint64_t tick) {
    return slot.owner != 0 && slot.count > 0 && slot.tick <= tick && tick - slot.tick <= kStaleTicks;
}

// 半径 radius の弾が start から direction へ進む間に、球へ触れ始める長さ（触れなければ負）。始めから重なっていれば 0。
float SweepSphere(Vec3 start, Vec3 direction, float radius, const Sphere& sphere) {
    const float reach = radius + sphere.radius;
    const Vec3 m = VectorMath::Difference(start, sphere.center);
    const float c = VectorMath::Dot(m, m) - reach * reach;
    if (c <= 0.0f)
        return 0.0f;
    const float b = VectorMath::Dot(m, direction);
    if (b >= 0.0f)
        return -1.0f;
    const float disc = b * b - c;
    if (disc < 0.0f)
        return -1.0f;
    return -b - std::sqrt(disc);
}

} // namespace

void Publish(uint64_t owner, uint64_t tick, const Sphere* spheres, size_t count) {
    Owner* slot = FindOrAdd(owner);
    if (slot == nullptr)
        return;
    slot->tick = tick;
    slot->count = spheres != nullptr ? std::min(count, kSphereCapacity) : 0;
    std::copy_n(spheres, slot->count, slot->spheres.begin());
}

void Withdraw(uint64_t owner) {
    if (Owner* slot = Find(owner))
        *slot = {};
}

bool Sweep(Vec3 start, Vec3 direction, float maxDistance, float radius, uint64_t tick, Hit& out) {
    bool found = false;
    for (const Owner& slot : g_owners) {
        if (!Fresh(slot, tick))
            continue;
        for (size_t i = 0; i < slot.count; ++i) {
            const Sphere& sphere = slot.spheres[i];
            const float t = SweepSphere(start, direction, std::max(0.0f, radius), sphere);
            if (t < 0.0f || t > maxDistance)
                continue;
            // 同じ長さなら頭を先に取る。
            const bool better = !found || t < out.distance ||
                                (t == out.distance && sphere.part == Part::Head && out.part != Part::Head);
            if (!better)
                continue;
            out = {slot.owner, sphere.part, t};
            found = true;
        }
    }
    return found;
}

void Report(const Hit& hit, float damage, Vec3 direction, bool strong, Vec3 at, bool fire) {
    Owner* slot = Find(hit.owner);
    if (slot == nullptr)
        return;
    Received& inbox = slot->inbox;
    if (hit.part == Part::Head) {
        ++inbox.headHits;
        inbox.headDamage += std::max(0.0f, damage);
    } else {
        ++inbox.bodyHits;
        inbox.bodyDamage += std::max(0.0f, damage);
    }
    inbox.lastDirection = direction;
    inbox.strong = inbox.strong || strong;
    inbox.lastAt = at;
    inbox.fire = inbox.fire || fire;
}

Received Take(uint64_t owner) {
    Owner* slot = Find(owner);
    if (slot == nullptr)
        return {};
    const Received received = slot->inbox;
    slot->inbox = {};
    return received;
}

void Clear() { g_owners.fill({}); }

} // namespace Project_TD2_2::ShotTargets
