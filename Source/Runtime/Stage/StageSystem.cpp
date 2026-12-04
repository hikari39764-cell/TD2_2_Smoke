#include "StageSystem.h"

#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/LocalFogView.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Player/Player.h"
#include "StageBarrier.h"
#include "StageCrossing.h"
#include "StageRules.h"

namespace Project_TD2_2 {
namespace {

// 開いた壁の当たりを下げる距離。島の底（縁から 45 m）より十分下で、誰も届かない。
constexpr float kOpenDropMeters = 1000.0f;
// 局所の霧の番号（物体ごと）。渡りの霧と壁の霞は別の物体に付くので、同じ番号でよい。
constexpr uint64_t kFogInstance = 1u;

HIKARI::GameProjectFloat3 ToFloat3(HIKARI::Vec3 v) { return {v.x, v.y, v.z}; }

// 壁の当たりを、閉じていれば置いた位置へ、開いていれば下へ動かす。向きと大きさはそのまま。
void PlaceBarrier(HIKARI::ObjectView object, StageBarrier& barrier) {
    HIKARI::GameProjectTransform transform{};
    if (!object.GetWorldTransform(transform))
        return;
    transform.position = ToFloat3(barrier.homePosition);
    if (!barrier.closed)
        transform.position.y -= kOpenDropMeters;
    if (!object.SetWorldTransform(transform).Accepted())
        return;
    barrier.placedClosed = barrier.closed;
    const std::string_view name = object.GetName();
    GameLog::InfoBounded<160>("Stage", "Barrier %.*s %s", static_cast<int>(name.size()), name.data(),
                              barrier.closed ? "closed" : "open");
}

void StepBarriers() {
    ComponentLookup::ForEachGame<StageBarrier>([](HIKARI::ObjectView object, StageBarrier& barrier) {
        if (!barrier.started) {
            HIKARI::GameProjectTransform transform{};
            if (!object.GetWorldTransform(transform))
                return;
            barrier.homePosition = {transform.position.x, transform.position.y, transform.position.z};
            barrier.closed = barrier.closedAtStart;
            barrier.placedClosed = true;
            barrier.started = true;
        }
        if (barrier.closed != barrier.placedClosed)
            PlaceBarrier(object, barrier);
    });
}

bool FindPlayerPosition(HIKARI::GameProjectFloat3& outPosition) {
    bool found = false;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) {
        HIKARI::GameProjectTransform transform{};
        if (!found && object.GetWorldTransform(transform)) {
            outPosition = transform.position;
            found = true;
        }
    });
    return found;
}

void CloseBackWall(HIKARI::WorldView& world, const StageCrossing& crossing) {
    if (!crossing.backWall.IsAlive())
        return;
    const HIKARI::ObjectView wall = world.FindObject(HIKARI::Extend::HandleOf(crossing.backWall));
    if (!wall.IsValid())
        return;
    if (StageBarrier* barrier = ComponentLookup::GameOnObject<StageBarrier>(wall))
        barrier->closed = true;
}

void StepCrossings(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    HIKARI::GameProjectFloat3 player{};
    const bool hasPlayer = FindPlayerPosition(player);
    ComponentLookup::ForEachGame<StageCrossing>([&](HIKARI::ObjectView object, StageCrossing& crossing) {
        if (crossing.crossed) {
            crossing.coverTime += frame.fixedDt;
            crossing.windOffset.x += crossing.fogWind.x * frame.fixedDt;
            crossing.windOffset.y += crossing.fogWind.y * frame.fixedDt;
            crossing.windOffset.z += crossing.fogWind.z * frame.fixedDt;
            return;
        }
        HIKARI::GameProjectTransform box{};
        if (!hasPlayer || !object.GetWorldTransform(box) || !StageRules::IsInsideBox(box, player))
            return;
        crossing.crossed = true;
        CloseBackWall(world, crossing);
        const std::string_view name = object.GetName();
        GameLog::InfoBounded<160>("Stage", "Crossed %.*s tick=%llu", static_cast<int>(name.size()), name.data(),
                                  static_cast<unsigned long long>(frame.fixedTickIndex));
    });
}

// 閉じている壁の霞。幅と高さは物体の大きさ、厚みは wallDepth。
void SubmitBarrierWalls(HIKARI::WorldView& world) {
    const HIKARI::LocalFogView fog = world.GetLocalFog();
    ComponentLookup::ForEachGame<StageBarrier>([&](HIKARI::ObjectView object, StageBarrier& barrier) {
        HIKARI::GameProjectLocalFogVolume volume{};
        if (!barrier.started || !barrier.closed || !barrier.showWall ||
            !object.GetWorldTransform(volume.worldTransform))
            return;
        volume.worldTransform.scale.z = barrier.wallDepth;
        volume.color = {barrier.wallColor.r, barrier.wallColor.g, barrier.wallColor.b};
        volume.density = barrier.wallDensity;
        volume.edgeFalloff = barrier.wallEdgeFalloff;
        volume.noiseStrength = barrier.wallNoiseStrength;
        volume.noiseScale = barrier.wallNoiseScale;
        (void)fog.Submit(object.GetHandle(), kFogInstance, volume);
    });
}

void SubmitCoverFog(HIKARI::WorldView& world) {
    const HIKARI::LocalFogView fog = world.GetLocalFog();
    ComponentLookup::ForEachGame<StageCrossing>([&](HIKARI::ObjectView object, StageCrossing& crossing) {
        if (!crossing.crossed || !crossing.fogBox.IsAlive())
            return;
        const HIKARI::ObjectView box = world.FindObject(HIKARI::Extend::HandleOf(crossing.fogBox));
        HIKARI::GameProjectLocalFogVolume volume{};
        if (!box.IsValid() || !box.GetWorldTransform(volume.worldTransform))
            return;
        volume.color = {crossing.fogColor.r, crossing.fogColor.g, crossing.fogColor.b};
        volume.density = crossing.fogDensity * StageRules::CoverAmount(crossing.coverTime, crossing.coverSeconds);
        volume.scatteringIntensity = crossing.fogScattering;
        volume.edgeFalloff = crossing.fogEdgeFalloff;
        volume.noiseStrength = crossing.fogNoiseStrength;
        volume.noiseScale = crossing.fogNoiseScale;
        volume.noiseOffset = ToFloat3(crossing.windOffset);
        (void)fog.Submit(object.GetHandle(), kFogInstance, volume);
    });
}

} // namespace

namespace StageSystem {

void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlayingFixed(frame))
        return;
    StepCrossings(world, frame);
    StepBarriers();
}

void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext&) {
    SubmitBarrierWalls(world);
    SubmitCoverFog(world);
}

} // namespace StageSystem
} // namespace Project_TD2_2
