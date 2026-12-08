#include "FinalPhaseStage.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/ActionViews.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossPhaseShift.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Player/PlayerLook.h"
#include "../Player/PlayerRules.h"
#include "SerpentRules.h"

namespace Project_TD2_2::FinalPhaseStage {
namespace {

using namespace BossMath;

// 舞台を置き直す時の、プレイヤーの置き場所の頼みの出し元と優先度（変わり目の演出と同じ段）。
constexpr uint64_t kPlaceSource = 0x54443246494E4Cull;
constexpr int32_t kPlacePriority = 50;
// 舞台の地面を探す下向きのレイの、始まりを印より上にする量と、届く長さ (m)。
constexpr float kRayAbove = 5.0f;
constexpr float kRayReach = 40.0f;
// プレイヤーがこれより近い時は、向きが決まらないので向きを変えない (m)。
constexpr float kFaceMinDistance = 0.5f;
// 置いた次の tick に、足がこれより深く地面の下にあれば中心を持ち上げる (m)。
constexpr float kStandTolerance = 0.02f;

bool FindGround(HIKARI::WorldView& world, Vec3 at, uint64_t ignored, float& outY) {
    HIKARI::GameProjectPhysicsRaycastQuery down{};
    down.origin = {at.x, at.y + kRayAbove, at.z};
    down.direction = {0.0f, -1.0f, 0.0f};
    down.maxDistance = kRayReach;
    down.filter.ignoredObjectHandle = ignored;
    down.filter.includeTriggers = 0;
    HIKARI::GameProjectPhysicsHit hit{};
    if (!world.GetPhysicsQueries().Raycast(down, hit) || !std::isfinite(hit.position.y))
        return false;
    outY = hit.position.y;
    return true;
}

bool Teleport(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle player, Vec3 position, Quat rotation,
              uint8_t clearVelocity) {
    HIKARI::GameProjectKinematicTeleport teleport{};
    teleport.objectHandle = player.value;
    teleport.sourceId = kPlaceSource;
    teleport.priority = kPlacePriority;
    teleport.position = position;
    teleport.rotation = rotation;
    teleport.clearVelocity = clearVelocity;
    return world.GetMotion().RequestTeleport(teleport);
}

// 高低のある地面へ置き直した直後、足が埋まっていれば当たりの中心を持ち上げる。
void KeepAboveGround(BossFrame& frame, const FinalPhase& final) {
    const HIKARI::ObjectView object = frame.world.FindObject(frame.playerObject);
    HIKARI::GameProjectTransform transform{};
    if (!object.IsValid() || !object.GetWorldTransform(transform))
        return;
    const BossPhaseShiftRules::PlayerStand stand = BossPhaseShiftRules::MeasurePlayerStand(
        frame.world, frame.playerObject, transform.position, final.state.origin.y);
    const float feet = transform.position.y - stand.halfHeight;
    if (!stand.groundFound || feet >= stand.ground - kStandTolerance)
        return;
    const bool placed =
        Teleport(frame.world, frame.playerObject,
                 {transform.position.x, stand.ground + stand.halfHeight, transform.position.z}, transform.rotation, 0u);
    GameLog::InfoBounded<200>("Boss", "FinalPlaceFix tick=%llu ok=%d feet=%.3f ground=%.3f",
                              static_cast<unsigned long long>(frame.boss.tick), static_cast<int>(placed),
                              static_cast<double>(feet), static_cast<double>(stand.ground));
}

void AddBinding(Bindings& out, uint32_t& count, const std::string& slot, HIKARI::GameProjectObjectHandle object) {
    if (slot.empty() || object.value == 0u || count >= out.size())
        return;
    HIKARI::GameProjectSequenceBinding& binding = out[count++];
    binding = {};
    std::strncpy(binding.slotName, slot.c_str(), sizeof(binding.slotName) - 1);
    binding.object = object;
}

HIKARI::GameProjectObjectHandle HandleIfValid(HIKARI::WorldView& world, const HIKARI::Entity& entity) {
    if (!entity.IsAlive())
        return {};
    const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(entity));
    return object.IsValid() ? object.GetHandle() : HIKARI::GameProjectObjectHandle{};
}

} // namespace

void Choose(BossFrame& frame, FinalPhase& final, HIKARI::ObjectView bossObject) {
    HIKARI::WorldView& world = frame.world;
    Boss& boss = frame.boss;
    FinalPhaseState& state = final.state;
    Vec3 origin = boss.ground;
    float yaw = state.yaw;
    const char* by = "boss";
    const HIKARI::GameProjectObjectHandle markerHandle = HandleIfValid(world, final.finalStageObject);
    const HIKARI::ObjectView marker = world.FindObject(markerHandle);
    HIKARI::GameProjectTransform mark{};
    if (markerHandle.value != 0u && marker.GetWorldTransform(mark)) {
        origin = mark.position;
        yaw = YawOf(VectorMath::Rotate(mark.rotation, {0.0f, 0.0f, 1.0f}));
        by = "marker";
        state.stageFromMarker = true;
    } else if (frame.player != nullptr && FlatLength(Sub(frame.playerCenter, boss.ground)) >= kFaceMinDistance) {
        yaw = YawOf(Sub(frame.playerCenter, boss.ground));
    }
    float ground = origin.y;
    const bool found = FindGround(world, origin, bossObject.GetHandle().value, ground);
    const float lifted = ground - origin.y;
    origin.y = ground;
    // 印は測った地面へ、水平の向きだけで置き直す（資産のカメラはこの印に付く）。
    if (state.stageFromMarker) {
        HIKARI::GameProjectTransform placed = mark;
        placed.position = origin;
        placed.rotation = YawRotation(yaw);
        (void)marker.SetWorldTransform(placed);
    }
    state.origin = origin;
    state.yaw = yaw;
    boss.ground = origin;
    boss.yaw = yaw;
    boss.velocity = {};
    // 体の補間（前の tick との間）をやめる：舞台へ置き直したのは切り替えなので、間を滑らせない。
    boss.ticksSeen = 0;
    if (frame.player != nullptr) {
        state.placeAt =
            Add(origin, Add(Mul(Forward(yaw), final.finalPlayerDistance), Vec3{0.0f, final.finalPlayerLift, 0.0f}));
        state.placePending = true;
    }
    ComponentLookup::ForEachGame<Serpent>(
        [&](HIKARI::ObjectView, Serpent& serpent) { SerpentRules::SetStage(serpent, origin, yaw); });
    GameLog::InfoBounded<320>(
        "Boss",
        "FinalStage tick=%llu by=%s ground=%s lifted=%.3f origin=(%.2f,%.2f,%.2f) yaw=%.3f player=(%.2f,%.2f,%.2f)",
        static_cast<unsigned long long>(boss.tick), by, found ? "ray" : "marker", static_cast<double>(lifted),
        static_cast<double>(origin.x), static_cast<double>(origin.y), static_cast<double>(origin.z),
        static_cast<double>(yaw), static_cast<double>(state.placeAt.x), static_cast<double>(state.placeAt.y),
        static_cast<double>(state.placeAt.z));
}

void PlacePlayer(BossFrame& frame, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    const bool hasPlayer = frame.player != nullptr && frame.playerObject.value != 0u;
    if (state.placeCheckPending && hasPlayer) {
        state.placeCheckPending = false;
        KeepAboveGround(frame, final);
    }
    if (!state.placePending || !hasPlayer)
        return;
    state.placePending = false;
    Vec3 at = state.placeAt;
    const Vec3 facing = FlatNormalize(Sub(state.origin, at), Forward(state.yaw + kPi));
    // 置く高さ：placeAt の y は「舞台の足元＋finalPlayerLift」。物体の位置はコライダーの中心なので、置く所の地面に
    // 高さの半分を足して中心を置く。
    const float lift = at.y - state.origin.y;
    const BossPhaseShiftRules::PlayerStand stand =
        BossPhaseShiftRules::MeasurePlayerStand(frame.world, frame.playerObject, at, state.origin.y);
    at.y = stand.ground + stand.halfHeight + lift;
    // 回避や吹っ飛びの途中で演出に入っても、置いた所から流れて行かないよう、動作を打ち切って通常へ戻す。
    PlayerRules::SettleForCinematic(*frame.player);
    const bool placed = Teleport(frame.world, frame.playerObject, at, YawRotation(YawOf(facing)), 1u);
    PlayerRules::FaceDirection(*frame.player, facing);
    state.placeCheckPending = true;
    GameLog::InfoBounded<240>(
        "Boss", "FinalPlacePlayer tick=%llu ok=%d at=(%.2f,%.2f,%.2f) ground=%.3f half=%.3f src=%s",
        static_cast<unsigned long long>(frame.boss.tick), static_cast<int>(placed), static_cast<double>(at.x),
        static_cast<double>(at.y), static_cast<double>(at.z), static_cast<double>(stand.ground),
        static_cast<double>(stand.halfHeight), stand.groundFound ? "ray" : "stage");
}

void TestMoveInward(BossFrame& frame, float centerX, float centerZ, float meters) {
    const HIKARI::ObjectView object = frame.world.FindObject(frame.playerObject);
    HIKARI::GameProjectTransform transform{};
    if (meters <= 0.0f || !object.IsValid() || !object.GetWorldTransform(transform))
        return;
    Vec3 at = transform.position;
    const float dx = centerX - at.x;
    const float dz = centerZ - at.z;
    const float flat = std::hypot(dx, dz);
    if (flat < 1.0e-3f)
        return;
    // いまの足もとの地面からの高さを保って、寄せた所の地面の上へ置く。
    float here = at.y;
    const bool stood = FindGround(frame.world, at, frame.playerObject.value, here);
    const float lift = stood ? at.y - here : 0.0f;
    const float move = std::min(meters, flat);
    at.x += dx / flat * move;
    at.z += dz / flat * move;
    float ground = at.y;
    bool found = false;
    // 高低があるので、上から何段か探す。
    for (float above = 30.0f; above >= 0.0f && !found; above -= 15.0f)
        found = FindGround(frame.world, {at.x, at.y + above, at.z}, frame.playerObject.value, ground);
    if (found)
        at.y = ground + lift;
    const bool placed = Teleport(frame.world, frame.playerObject, at, transform.rotation, 1u);
    GameLog::InfoBounded<200>("Boss", "FinalTestInward tick=%llu ok=%d ground=%d at=(%.2f,%.2f,%.2f)",
                              static_cast<unsigned long long>(frame.boss.tick), static_cast<int>(placed),
                              static_cast<int>(found), static_cast<double>(at.x), static_cast<double>(at.y),
                              static_cast<double>(at.z));
}

bool PlanBlast(BossFrame& frame, FinalPhase& final, float centerX, float centerZ) {
    FinalPhaseState& state = final.state;
    const HIKARI::ObjectView object = frame.world.FindObject(frame.playerObject);
    HIKARI::GameProjectTransform transform{};
    if (frame.player == nullptr || !object.IsValid() || !object.GetWorldTransform(transform))
        return false;
    const Vec3 here = transform.position;
    const float dx = here.x - centerX;
    const float dz = here.z - centerZ;
    const float flat = std::hypot(dx, dz);
    const float land = std::max(final.finalBlastLandMeters, 0.0f);
    const float knock = std::min(std::max(final.finalBlastKnockMeters, 0.0f), flat - land);
    // 着く所の近くにもういる（真ん中にいる）なら、飛ばさない。
    if (knock < 2.0f)
        return false;
    const Vec3 out{dx / flat, 0.0f, dz / flat};
    Vec3 landAt{centerX + out.x * land, here.y, centerZ + out.z * land};
    // 着く所の地面（高低があるので、上から何段か探す）。
    float ground = here.y;
    bool found = false;
    for (float above = 30.0f; above >= -30.0f && !found; above -= 15.0f)
        found = FindGround(frame.world, {landAt.x, here.y + above, landAt.z}, frame.playerObject.value, ground);
    if (!found)
        return false;
    landAt.y = ground;
    state.blastLand = landAt;
    state.blastFrom = {landAt.x + out.x * knock, ground, landAt.z + out.z * knock};
    state.blastAway = {-out.x, 0.0f, -out.z};
    // カメラ：着く所の奥（場の真ん中の向こう側）の低い所から、飛んで来るプレイヤー越しに、奥の大蛇を見上げる。
    const Vec3 side{-out.z, 0.0f, out.x};
    const float back = std::max(final.finalBlastCameraBack, 1.0f);
    state.blastEye = {landAt.x - out.x * back + side.x * final.finalBlastCameraSide,
                      ground + std::max(final.finalBlastCameraHeight, 0.2f),
                      landAt.z - out.z * back + side.z * final.finalBlastCameraSide};
    // カメラの下の地面が着く所より高い時（起伏の上）は、その地面からも同じだけ上げる（土手や草の中に埋まらない）。
    float eyeGround = ground;
    bool eyeFound = false;
    for (float above = 30.0f; above >= -30.0f && !eyeFound; above -= 15.0f)
        eyeFound = FindGround(frame.world, {state.blastEye.x, here.y + above, state.blastEye.z},
                              frame.playerObject.value, eyeGround);
    if (eyeFound)
        state.blastEye.y = std::max(state.blastEye.y, eyeGround + std::max(final.finalBlastCameraHeight, 0.2f));
    state.blastTarget = {landAt.x + out.x * knock, state.blastEye.y + final.finalBlastCameraLookUp,
                         landAt.z + out.z * knock};
    return true;
}

void PlaceAt(BossFrame& frame, Vec3 at, Vec3 facing) {
    if (frame.player == nullptr || frame.playerObject.value == 0u)
        return;
    const BossPhaseShiftRules::PlayerStand stand =
        BossPhaseShiftRules::MeasurePlayerStand(frame.world, frame.playerObject, at, at.y);
    at.y = stand.ground + stand.halfHeight;
    PlayerRules::SettleForCinematic(*frame.player);
    const Vec3 flat = FlatNormalize(facing, Forward(0.0f));
    const bool placed = Teleport(frame.world, frame.playerObject, at, YawRotation(YawOf(flat)), 1u);
    PlayerRules::FaceDirection(*frame.player, flat);
    GameLog::InfoBounded<200>("Boss", "FinalPlaceAt tick=%llu ok=%d at=(%.2f,%.2f,%.2f) ground=%.3f",
                              static_cast<unsigned long long>(frame.boss.tick), static_cast<int>(placed),
                              static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z),
                              static_cast<double>(stand.ground));
}

uint32_t Bind(HIKARI::WorldView& world, const Boss& boss, const FinalPhase& final, Bindings& out) {
    uint32_t count = 0;
    AddBinding(out, count, final.finalStageSlot, HandleIfValid(world, final.finalStageObject));
    AddBinding(out, count, final.finalBossSlot, HandleIfValid(world, boss.animBodyObject));
    HIKARI::GameProjectObjectHandle playerBody{};
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView, PlayerLook& look) {
        if (playerBody.value == 0u)
            playerBody = HandleIfValid(world, look.bodyObject);
    });
    AddBinding(out, count, final.finalPlayerSlot, playerBody);
    HIKARI::GameProjectObjectHandle serpent{};
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView object, Serpent&) {
        if (serpent.value == 0u)
            serpent = object.GetHandle();
    });
    AddBinding(out, count, final.finalSerpentSlot, serpent);
    return count;
}

} // namespace Project_TD2_2::FinalPhaseStage
