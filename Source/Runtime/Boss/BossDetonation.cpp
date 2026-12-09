#include "BossDetonation.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "BossMath.h"
#include "BossWaves.h"
#include "../Burn/BurnField.h"
#include "../Common/GameLog.h"
#include "../Common/GameSound.h"

namespace Project_TD2_2 {
namespace {
using namespace BossMath;

// 引爆の爆発のエフェクトを大きさ 1 で出す、当たる半径 (m)。
constexpr float kDetonateEffectRadius = 3.0f;

// 予定の爆ぜる tick を決める：刺した所からの距離 ÷ detonateSpeed の時刻に、1 tick に detonateMaxPerFrame まで。
// 越えた分は次の tick へ送る（予定は距離の順なので、時刻も順に並ぶ）。
void AssignTicks(const Boss& boss, BossDetonationState& state) {
    const float speed = std::max(0.01f, boss.detonateSpeed);
    const int perFrame = std::max(1, boss.detonateMaxPerFrame);
    uint64_t at = state.startTick;
    int used = 0;
    for (int k = 0; k < state.count; ++k) {
        BossDetonationBlast& blast = state.blasts[static_cast<size_t>(k)];
        const float distance = FlatLength(Sub(blast.center, state.origin));
        const uint64_t wanted =
            state.startTick + static_cast<uint64_t>(std::lround(distance / speed * kFramesPerSecond));
        if (wanted > at) {
            at = wanted;
            used = 0;
        }
        if (used >= perFrame) {
            ++at;
            used = 0;
        }
        ++used;
        blast.tick = at;
        blast.delaySeconds = static_cast<float>(at - state.startTick) / kFramesPerSecond;
    }
}

// 1 つ爆ぜる：その団の火を消し、範囲にいるプレイヤーへ当て（吹っ飛び・燃え移り。無敵なら抜ける）、見た目の爆発を頼む。
void Fire(BossFrame& frame, BossDetonationState& state, int index) {
    Boss& boss = frame.boss;
    BossDetonationBlast& blast = state.blasts[static_cast<size_t>(index)];
    blast.done = true;
    GameSound::PlayAt(Se::BossFireballMediumImpact, {blast.center.x, blast.center.y, blast.center.z});
    const float cleared = blast.plant ? 0.0f : BurnFieldAccess::ClearCluster(frame.world, blast.cluster);
    float playerDistance = -1.0f;
    bool dodged = false;
    if (frame.player != nullptr) {
        const Vec3 offset = Sub(frame.playerCenter, blast.center);
        playerDistance = FlatLength(offset);
        // 地面の爆発なので、体の中心が半径より高い所（跳んで越える・筋斗雲）には届かない。
        blast.reached = playerDistance <= blast.radius + boss.playerHitRadius && offset.y <= blast.radius;
        if (blast.reached && boss.detonateDamage > 0)
            blast.playerHit = BossWaves::HitPlayer(frame, boss.detonateDamage, offset, true, state.move, state.strike,
                                                   "detonate", true, &dodged);
    }
    // 見た目：芯は場の火の域の火球、その上に引爆の爆発のエフェクト（炎・爆炎・黒い煙・閃光）。大きさは当たりの半径に
    // 合わせて大きくする。
    if (boss.detonateBlastScale > 0.0f || boss.detonateEffectScale > 0.0f) {
        const float grow = boss.detonateRadius > 0.0f ? blast.radius / boss.detonateRadius : 1.0f;
        const float scale = boss.detonateBlastScale * std::max(1.0f, grow);
        const float lift = boss.hitBlastRadius * scale * 0.5f;
        BossWaves::AddBlast(boss, {.pushPending = true,
                                   .effectPending = true,
                                   .fire = true,
                                   .leavesFog = false,
                                   .detonate = true,
                                   .detonateLite = index >= boss.detonateEffectFullMax,
                                   .effectScale = boss.detonateEffectScale * blast.radius / kDetonateEffectRadius,
                                   .scale = scale,
                                   .position = {blast.center.x, blast.center.y + lift, blast.center.z}});
    }
    GameLog::InfoBounded<384>(
        "Boss",
        "Detonate tick=%llu index=%d plant=%d at=(%.2f,%.2f) radius=%.2f cluster=%.2f area=%.2f delay=%.3f "
        "playerDistance=%.2f reached=%d hit=%d dodged=%d cleared=%.2f",
        static_cast<unsigned long long>(boss.tick), index, static_cast<int>(blast.plant),
        static_cast<double>(blast.center.x), static_cast<double>(blast.center.z), static_cast<double>(blast.radius),
        static_cast<double>(blast.clusterRadius), static_cast<double>(blast.cluster.area),
        static_cast<double>(blast.delaySeconds), static_cast<double>(playerDistance), static_cast<int>(blast.reached),
        static_cast<int>(blast.playerHit), static_cast<int>(dodged), static_cast<double>(cleared));
}

void LogDone(const Boss& boss, const BossDetonationState& state, const char* event) {
    int hits = 0, reached = 0;
    for (int k = 0; k < state.fired; ++k) {
        hits += state.blasts[static_cast<size_t>(k)].playerHit ? 1 : 0;
        reached += state.blasts[static_cast<size_t>(k)].reached ? 1 : 0;
    }
    GameLog::InfoBounded<256>("Boss", "%s tick=%llu count=%d fired=%d found=%d hits=%d reached=%d span=%.3f", event,
                              static_cast<unsigned long long>(boss.tick), state.count, state.fired, state.found, hits,
                              reached, static_cast<double>(boss.tick - state.startTick) / kFramesPerSecond);
}

} // namespace

void BossDetonation::Schedule(BossFrame& frame, int move, int strike, HIKARI::GameProjectFloat3 plant) {
    Boss& boss = frame.boss;
    BossDetonationState& state = boss.detonation;
    if (state.running)
        LogDone(boss, state, "DetonateDropped");
    state = {};
    const int limit = std::clamp(boss.detonateMaxBlasts, 0, static_cast<int>(kBossDetonationCapacity));
    if (limit <= 0)
        return;
    state.running = true;
    state.startTick = boss.tick;
    state.origin = plant;
    state.move = move;
    state.strike = strike;
    // 先頭は刺した所そのもの。
    BossDetonationBlast& first = state.blasts[0];
    first.plant = true;
    first.center = plant;
    first.clusterRadius = std::max(0.0f, boss.detonatePlantRadius);
    first.radius = std::max(0.0f, boss.detonateRadius) + first.clusterRadius;
    state.count = 1;
    // 残りの枠へ、燃えている団を大きい方から入れ、刺した所から近い順に並べる。
    std::array<BurnCluster, kBossDetonationCapacity> clusters{};
    const size_t room = static_cast<size_t>(limit - 1);
    const size_t found =
        room > 0 ? BurnFieldAccess::GatherClusters(frame.world, plant, boss.detonateClusterSize, clusters.data(), room)
                 : 0;
    const size_t kept = std::min(found, room);
    std::sort(clusters.begin(), clusters.begin() + static_cast<std::ptrdiff_t>(kept),
              [](const BurnCluster& a, const BurnCluster& b) { return a.distance < b.distance; });
    for (size_t k = 0; k < kept; ++k) {
        BossDetonationBlast& blast = state.blasts[static_cast<size_t>(state.count++)];
        blast.cluster = clusters[k];
        blast.center = clusters[k].center;
        blast.clusterRadius = clusters[k].radius;
        blast.radius = std::max(0.0f, boss.detonateRadius) + clusters[k].radius;
    }
    state.found = static_cast<int>(found);
    AssignTicks(boss, state);
    GameLog::InfoBounded<256>(
        "Boss", "DetonatePlan tick=%llu plant=(%.2f,%.2f) found=%zu kept=%zu burningArea=%.2f lastDelay=%.3f",
        static_cast<unsigned long long>(boss.tick), static_cast<double>(plant.x), static_cast<double>(plant.z), found,
        kept, static_cast<double>(BurnFieldAccess::GetBurningArea(frame.world)),
        static_cast<double>(state.blasts[static_cast<size_t>(state.count - 1)].delaySeconds));
}

void BossDetonation::Step(BossFrame& frame) {
    Boss& boss = frame.boss;
    BossDetonationState& state = boss.detonation;
    if (!state.running)
        return;
    if (boss.state == BossState::Dead) {
        LogDone(boss, state, "DetonateDropped");
        state.running = false;
        return;
    }
    while (state.fired < state.count && state.blasts[static_cast<size_t>(state.fired)].tick <= boss.tick)
        Fire(frame, state, state.fired++);
    if (state.fired >= state.count) {
        state.running = false;
        LogDone(boss, state, "DetonateDone");
    }
}

void BossDetonation::Clear(Boss& boss) { boss.detonation = {}; }

} // namespace Project_TD2_2
