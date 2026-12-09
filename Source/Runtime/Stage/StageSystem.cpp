#include "StageSystem.h"

#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/LocalFogView.h"
#include "../Common/ComponentLookup.h"
#include "../Common/SessionMemory.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/VectorMath.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"
#include "StageBarrier.h"
#include "StageCrossing.h"
#include "StageRules.h"

namespace Project_TD2_2 {
namespace {

// 開いた壁の当たりを下げる距離。島の底（縁から 45 m）より十分下で、誰も届かない。
constexpr float kOpenDropMeters = 1000.0f;
// やり直しでプレイヤーを戻り場所へ置き直す時の、置き直しの出どころと優先度。
constexpr uint64_t kRespawnSource = 0x5354414745524553ull; // "STAGERES"
constexpr int32_t kRespawnPriority = 100;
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

// プレイヤーを戻り場所（物体の位置と向き）へ移し、体の向きも戻り場所の前（+Z）へそろえ、体が着いたらカメラを背中側へ
// 一度に据える（置き直しを追いかけない）。
void PlaceAtRespawn(HIKARI::WorldView& world, const StageCrossing& crossing) {
    if (!crossing.respawnPoint.IsAlive())
        return;
    HIKARI::GameProjectTransform point{};
    if (!world.FindObject(HIKARI::Extend::HandleOf(crossing.respawnPoint)).GetWorldTransform(point))
        return;
    bool placed = false;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        if (placed)
            return;
        // 物理（キネマティック）の持ち主に置き直しを頼む。物体の変換を直に書くと、物理が前の位置で上書きする。
        HIKARI::GameProjectKinematicTeleport teleport{};
        teleport.objectHandle = object.GetHandle().value;
        teleport.sourceId = kRespawnSource;
        teleport.priority = kRespawnPriority;
        teleport.position = point.position;
        teleport.rotation = point.rotation;
        teleport.clearVelocity = 1u;
        placed = world.GetMotion().RequestTeleport(teleport);
        // 体の向き（移動の向き・物理へ渡す回転のもと）も戻り場所の向きにする。変えないと、次の tick で前の向きへ回り戻る。
        PlayerRules::FaceDirection(player, VectorMath::Rotate(point.rotation, {0.0f, 0.0f, 1.0f}));
        player.cameraSnapRequested = true;
        player.cameraSnapAt = point.position;
        player.cameraSnapWaitFrames = 0;
    });
    GameLog::InfoBounded<160>("Stage", "Respawn placed=%d at=%.2f,%.2f,%.2f", placed ? 1 : 0,
                              static_cast<double>(point.position.x), static_cast<double>(point.position.y),
                              static_cast<double>(point.position.z));
}

// やり直しの後（シーンの始め）：この Play で前に渡り終えていた渡りなら、渡り終えたままにする（後ろの壁を閉じ、霧は
// 濃くなりきった所から）。プレイヤーは戻り場所に置く。
void RestoreCrossing(HIKARI::WorldView& world, HIKARI::ObjectView object, StageCrossing& crossing) {
    crossing.restoreChecked = true;
    const SessionMemory* memory = CurrentSessionMemory();
    const std::string_view name = object.GetName();
    if (crossing.crossed || memory == nullptr || memory->crossedStage.empty() || name != memory->crossedStage)
        return;
    crossing.crossed = true;
    crossing.coverTime = crossing.coverSeconds;
    CloseBackWall(world, crossing);
    GameLog::InfoBounded<160>("Stage", "Restore %.*s", static_cast<int>(name.size()), name.data());
    PlaceAtRespawn(world, crossing);
}

void StepCrossings(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    ComponentLookup::ForEachGame<StageCrossing>([&](HIKARI::ObjectView object, StageCrossing& crossing) {
        if (!crossing.restoreChecked)
            RestoreCrossing(world, object, crossing);
    });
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
        if (SessionMemory* memory = CurrentSessionMemory())
            memory->crossedStage.assign(name.data(), name.size());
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
    // 壁を先に始める（始めに closedAtStart から決まる）。渡りが閉じた壁は次の tick に当たりが動く。
    StepBarriers();
    StepCrossings(world, frame);
}

void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext&) {
    SubmitBarrierWalls(world);
    SubmitCoverFog(world);
}

} // namespace StageSystem
} // namespace Project_TD2_2
