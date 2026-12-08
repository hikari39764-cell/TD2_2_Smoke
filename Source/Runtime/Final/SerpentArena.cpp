#include "SerpentArena.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "../Common/GameLog.h"
#include "../Common/ShotTargets.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "SerpentAttacks.h"
#include "SerpentMotion.h"
#include "SerpentSway.h"

namespace Project_TD2_2::SerpentArena {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Add;
using VectorMath::Difference;
using VectorMath::Dot;
using VectorMath::Length;
using VectorMath::Normalize;
using VectorMath::Scale;

constexpr float kTiny = 1e-4f;
// 伏せる所に着いたとみなす距離 (m) と、着く前に速さを落とす強さ（速さの上限＝残りの距離 × これ。1/秒）。
constexpr float kDownArriveMeters = 0.5f;
constexpr float kDownBrakeRate = 2.5f;
// 伏せに行く・逃げる間は、向きを変える速さをこの倍にする（落ちる・逃げる勢い）。
constexpr float kRushTurnScale = 2.0f;
// 地面を探す光線：伏せる所のこの高さ上から、下へこの長さ。
constexpr float kGroundProbeAbove = 60.0f;
constexpr float kGroundProbeReach = 200.0f;
// 胴の当たりの球を置く間（球の半径に対する倍率）。
constexpr float kBodySphereSpacingShare = 1.5f;
// 上下のうねりの位相のずれ（内外のうねりと山を揃えない）。
constexpr float kBobPhase = 1.3f;

float AngleOf(const Serpent& serpent, Vec3 point) {
    return std::atan2(point.z - serpent.arenaCenterZ, point.x - serpent.arenaCenterX);
}

// 外周の上の点：中心からの角度 angle、外周の上の道のり s（うねりの位相）。
Vec3 RingPoint(const Serpent& serpent, float angle, float s) {
    const float weave =
        serpent.arenaWeaveMeters * std::sin(VectorMath::kTau * s / std::max(serpent.arenaWeaveWavelength, 1.0f));
    const float bob = serpent.arenaBobMeters *
                      std::sin(VectorMath::kTau * s / std::max(serpent.arenaBobWavelength, 1.0f) + kBobPhase);
    const float radius = std::max(1.0f, serpent.arenaRadius + weave);
    return {serpent.arenaCenterX + radius * std::cos(angle), serpent.arenaHeight + bob,
            serpent.arenaCenterZ + radius * std::sin(angle)};
}

// うねりの無い外周の円から、頭までの距離 (m)。
float RingOffset(const Serpent& serpent, Vec3 head) {
    const float flat = std::hypot(head.x - serpent.arenaCenterX, head.z - serpent.arenaCenterZ);
    return std::hypot(flat - serpent.arenaRadius, head.y - serpent.arenaHeight);
}

// 単位方向 from を to へ、最大 maxAngle（ラジアン）だけ回す。
Vec3 TurnTo(Vec3 from, Vec3 to, float maxAngle) {
    const float angle = std::acos(std::clamp(Dot(from, to), -1.0f, 1.0f));
    if (angle <= maxAngle || angle <= kTiny)
        return to;
    return VectorMath::TurnToward(from, to, maxAngle / angle);
}

// 頭を desired（長さ 1）へ回しながら、速さ speed（swayMaxSpeed まで）で 1 tick 進める。
void SteerAt(Serpent& serpent, Vec3 desired, float speed, float turnScale, float dt) {
    SerpentState& state = serpent.state;
    const float maxTurn = serpent.arenaTurnDegreesPerSecond * VectorMath::kRadiansPerDegree * turnScale * dt;
    const Vec3 forward = TurnTo(Normalize(state.headForward, {0.0f, 0.0f, 1.0f}), desired, maxTurn);
    const Vec3 velocity = Scale(forward, std::clamp(speed, 0.0f, std::max(serpent.swayMaxSpeed, 0.0f)));
    SerpentMotion::SetHead(serpent, Add(state.headPosition, Scale(velocity, dt)), velocity, dt);
}

// 頭を desired（長さ 1）へ回しながら、速さを targetSpeed へ寄せて 1 tick 進める。
void Steer(Serpent& serpent, Vec3 desired, float targetSpeed, float turnScale, float dt) {
    const float change = std::max(0.0f, serpent.arenaAcceleration) * dt;
    const float now = serpent.state.speed;
    SteerAt(serpent, desired, std::max(0.0f, now + std::clamp(targetSpeed - now, -change, change)), turnScale, dt);
}

void Log(const Serpent& serpent, const char* what, uint64_t tick) {
    const SerpentArenaRuntime& arena = serpent.arena;
    const Vec3 head = serpent.state.headPosition;
    GameLog::InfoBounded<320>("Serpent",
                              "Arena%s tick=%llu move=%s health=%.1f/%.1f headHits=%d pending=%d hits=%d/%d downs=%d "
                              "head=(%.2f,%.2f,%.2f) speed=%.2f",
                              what, static_cast<unsigned long long>(tick), MoveName(arena.move),
                              static_cast<double>(arena.health), static_cast<double>(arena.maxHealth), arena.headHits,
                              static_cast<int>(arena.downPending), arena.hitsHead, arena.hitsBody, arena.downs,
                              static_cast<double>(head.x), static_cast<double>(head.y), static_cast<double>(head.z),
                              static_cast<double>(serpent.state.speed));
}

void Enter(Serpent& serpent, SerpentArenaMove move, uint64_t tick) {
    serpent.arena.move = move;
    serpent.arena.moveSeconds = 0.0f;
    Log(serpent, "Move", tick);
}

// 崩れ：頭がいた所から島の中心へ寄せた所の地面へ伏せる。
void EnterDown(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    const Vec3 head = serpent.state.headPosition;
    const Vec3 center{serpent.arenaCenterX, head.y, serpent.arenaCenterZ};
    const Vec3 inward = Normalize(Difference(center, {head.x, head.y, head.z}), {0.0f, 0.0f, 0.0f});
    const float flat = std::hypot(head.x - center.x, head.z - center.z);
    Vec3 at = Add(head, Scale(inward, std::min(serpent.arenaDownInward, flat)));
    HIKARI::GameProjectPhysicsRaycastQuery query{};
    query.origin = {at.x, std::max(head.y, serpent.arenaHeight) + kGroundProbeAbove, at.z};
    query.direction = {0.0f, -1.0f, 0.0f};
    query.maxDistance = kGroundProbeReach;
    query.filter.includeTriggers = 0;
    HIKARI::GameProjectPhysicsHit hit{};
    const bool found = world.GetPhysicsQueries().Raycast(query, hit) && std::isfinite(hit.position.y);
    at.y = (found ? hit.position.y : serpent.arenaDownFallbackHeight) + serpent.arenaDownLift;
    arena.downAt = at;
    arena.downPending = false;
    arena.headHits = 0;
    ++arena.downs;
    Enter(serpent, SerpentArenaMove::Down, tick);
    GameLog::InfoBounded<160>("Serpent", "ArenaDownAt tick=%llu ground=%s at=(%.2f,%.2f,%.2f)",
                              static_cast<unsigned long long>(tick), found ? "ray" : "fallback",
                              static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z));
}

void EnterFlee(Serpent& serpent, uint64_t tick) {
    serpent.arena.health = 0.0f;
    serpent.arena.downPending = false;
    Enter(serpent, SerpentArenaMove::Flee, tick);
}

// 受け箱の当たり（と確かめ用の当たり）を HP と体勢へ入れる。
void TakeHits(Serpent& serpent, HIKARI::ObjectView object, Vec3 shooter, float dt, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    ShotTargets::Received received = ShotTargets::Take(object.GetHandle().value);
    if (arena.move == SerpentArenaMove::Flee)
        return;
    if (received.headHits + received.bodyHits > 0)
        GameLog::InfoBounded<160>("Serpent",
                                  "ArenaShot tick=%llu head=%d body=%d headDamage=%.1f bodyDamage=%.1f strong=%d",
                                  static_cast<unsigned long long>(tick), received.headHits, received.bodyHits,
                                  static_cast<double>(received.headDamage), static_cast<double>(received.bodyDamage),
                                  static_cast<int>(received.strong));
    if (serpent.testArenaHitSeconds > 0.0f) {
        arena.testHitClock += dt;
        if (arena.testHitClock >= serpent.testArenaHitSeconds) {
            arena.testHitClock -= serpent.testArenaHitSeconds;
            ++received.headHits;
            received.headDamage += std::max(0.0f, serpent.testArenaHitDamage);
        }
    }
    if (received.headHits + received.bodyHits <= 0)
        return;
    if (received.headHits > 0)
        SerpentSway::Kick(serpent, shooter);
    const float damage =
        received.headDamage + received.bodyDamage * std::clamp(serpent.arenaBodyDamageShare, 0.0f, 1.0f);
    arena.health = std::max(0.0f, arena.health - damage);
    arena.damageTaken += damage;
    arena.hitsHead += received.headHits;
    arena.hitsBody += received.bodyHits;
    arena.headHits += received.headHits;
    if (arena.health <= 0.0f) {
        Log(serpent, "Hit", tick);
        EnterFlee(serpent, tick);
        return;
    }
    if (arena.headHits >= std::max(1, serpent.arenaHeadHitsToDown) && arena.move != SerpentArenaMove::Down)
        arena.downPending = true;
    Log(serpent, "Hit", tick);
}

// いまの動きを途中で変えてよいか（外周を回っている間だけ。崩れ・逃げは終わるまで続ける）。
bool Interruptible(const SerpentArenaRuntime& arena) { return arena.move == SerpentArenaMove::Circle; }

// 外周を回る 1 tick。戻り値は、ふだん頭が見る向き（うねりの無い外周の上の、先の点への向き。うねりで首を振らない）。
Vec3 StepCircle(Serpent& serpent, float dt) {
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const Vec3 head = state.headPosition;
    const float angle = AngleOf(serpent, head);
    const float ahead = serpent.arenaLookAheadMeters;
    const float carrotAngle = angle + static_cast<float>(arena.direction) * ahead / std::max(serpent.arenaRadius, 1.0f);
    const Vec3 carrot = RingPoint(serpent, carrotAngle, arena.travelled + ahead);
    const bool far = RingOffset(serpent, head) > serpent.arenaReturnDistance;
    const float speed = SerpentSway::CircleSpeed(serpent, far ? serpent.arenaReturnSpeed : serpent.arenaSpeed, dt);
    SteerAt(serpent, Normalize(Difference(carrot, head), state.headForward), speed, 1.0f, dt);
    arena.travelled += state.speed * dt;
    arena.angle = angle;
    const float lead = 2.0f * ahead;
    const float travelAngle = angle + static_cast<float>(arena.direction) * lead / std::max(serpent.arenaRadius, 1.0f);
    const Vec3 along{serpent.arenaCenterX + serpent.arenaRadius * std::cos(travelAngle), serpent.arenaHeight,
                     serpent.arenaCenterZ + serpent.arenaRadius * std::sin(travelAngle)};
    return far ? state.headForward : Normalize(Difference(along, state.headPosition), state.headForward);
}

void StepDown(Serpent& serpent, float dt, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const Vec3 to = Difference(arena.downAt, state.headPosition);
    const float distance = Length(to);
    if (distance > kDownArriveMeters) {
        Steer(serpent, Scale(to, 1.0f / distance), std::min(serpent.arenaDownSpeed, distance * kDownBrakeRate),
              kRushTurnScale, dt);
    } else {
        SerpentMotion::SetHead(serpent, state.headPosition, {0.0f, 0.0f, 0.0f}, dt);
    }
    if (arena.moveSeconds >= serpent.arenaDownSeconds)
        Enter(serpent, SerpentArenaMove::Circle, tick);
}

void StepFlee(Serpent& serpent, float dt) {
    SerpentState& state = serpent.state;
    const Vec3 head = state.headPosition;
    const Vec3 flatForward = Normalize({state.headForward.x, 0.0f, state.headForward.z}, {0.0f, 0.0f, 1.0f});
    const Vec3 out = Normalize({head.x - serpent.arenaCenterX, 0.0f, head.z - serpent.arenaCenterZ}, flatForward);
    const Vec3 desired = Normalize(Add(out, {0.0f, std::max(0.0f, serpent.arenaFleeClimb), 0.0f}), {0.0f, 1.0f, 0.0f});
    Steer(serpent, desired, serpent.arenaFleeSpeed, kRushTurnScale, dt);
}

// 弾の当たりの球：頭と、頭の後ろ arenaBodyHitLength m までの胴。逃げている間は出さない。
void PublishTargets(HIKARI::ObjectView object, const Serpent& serpent, uint64_t tick) {
    const uint64_t owner = object.GetHandle().value;
    const SerpentState& state = serpent.state;
    if (serpent.arena.move == SerpentArenaMove::Flee) {
        ShotTargets::Withdraw(owner);
        return;
    }
    std::array<ShotTargets::Sphere, ShotTargets::kSphereCapacity> spheres{};
    size_t count = 0;
    spheres[count++] = {state.headPosition, std::max(0.0f, serpent.arenaHeadHitRadius), ShotTargets::Part::Head};
    const float radius = state.bodyRadius * std::max(0.0f, serpent.arenaBodyHitScale);
    if (radius > kTiny) {
        const float spacing = std::max(radius * kBodySphereSpacingShare, 0.5f);
        float arc = 0.0f;
        float next = serpent.arenaHeadHitRadius + radius * 0.5f;
        for (size_t i = 1; i < state.spineCount && count < spheres.size(); ++i) {
            arc += Length(Difference(state.spine[i].position, state.spine[i - 1].position));
            if (arc > serpent.arenaBodyHitLength)
                break;
            if (arc < next)
                continue;
            spheres[count++] = {state.spine[i].position, radius, ShotTargets::Part::Body};
            next = arc + spacing;
        }
    }
    ShotTargets::Publish(owner, tick, spheres.data(), count);
}

// 大蛇の物体を頭の所へ置く（ロックオンのカメラと照準は、物体の位置を見る）。
void PlaceObject(HIKARI::ObjectView object, const Serpent& serpent) {
    HIKARI::GameProjectTransform transform{};
    if (!object.GetWorldTransform(transform))
        return;
    transform.position = serpent.state.headPosition;
    (void)object.SetWorldTransform(transform);
}

void Trace(const Serpent& serpent, uint64_t tick) {
    if (!TraceInterval::Due(serpent.traceEveryFrames, tick))
        return;
    const Vec3 head = serpent.state.headPosition;
    GameLog::InfoBounded<320>(
        "Serpent",
        "ArenaTrace tick=%llu move=%s moveSeconds=%.2f head=(%.2f,%.2f,%.2f) speed=%.2f ring=%.2f "
        "angle=%.3f length=%.1f health=%.1f headHits=%d",
        static_cast<unsigned long long>(tick), MoveName(serpent.arena.move),
        static_cast<double>(serpent.arena.moveSeconds), static_cast<double>(head.x), static_cast<double>(head.y),
        static_cast<double>(head.z), static_cast<double>(serpent.state.speed),
        static_cast<double>(RingOffset(serpent, head)), static_cast<double>(serpent.arena.angle),
        static_cast<double>(serpent.state.bodyLength), static_cast<double>(serpent.arena.health),
        serpent.arena.headHits);
}

} // namespace

void Begin(Serpent& serpent) {
    SerpentAttacks::Reset(serpent);
    SerpentSway::Begin(serpent);
    SerpentArenaRuntime& arena = serpent.arena;
    arena = {};
    arena.maxHealth = std::max(1.0f, serpent.arenaHealth);
    arena.health = arena.maxHealth;
    const SerpentState& state = serpent.state;
    arena.angle = AngleOf(serpent, state.headPosition);
    // 回る向き：今の進む向きに沿う向き（上から見て反時計回りの接線と比べる）。
    const Vec3 counter{-std::sin(arena.angle), 0.0f, std::cos(arena.angle)};
    arena.direction = Dot(state.headForward, counter) >= 0.0f ? 1 : -1;
    serpent.shrinkFrom = serpent.lengthCap > 0.0f ? serpent.lengthCap : serpent.arenaLength;
}

void Step(HIKARI::WorldView& world, HIKARI::ObjectView object, Serpent& serpent, const SerpentPlayerView& view,
          float dt, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    arena.moveSeconds += dt;
    // 体の長さ：演出の長さから戦いの長さへ、showShrinkSeconds で寄せる。
    const float shrink =
        serpent.showShrinkSeconds > 0.0f ? VectorMath::Clamp01(serpent.modeSeconds / serpent.showShrinkSeconds) : 1.0f;
    serpent.lengthCap = VectorMath::Lerp(serpent.shrinkFrom, serpent.arenaLength, shrink);
    const bool hasPlayer = view.player != nullptr;
    const Vec3 shooter = hasPlayer ? view.center
                                   : Difference(serpent.state.headPosition, Scale(serpent.state.headForward, 10.0f));
    TakeHits(serpent, object, shooter, dt, tick);
    if (arena.downPending && Interruptible(arena))
        EnterDown(world, serpent, tick);
    Vec3 travel = serpent.state.headForward;
    switch (arena.move) {
    case SerpentArenaMove::Circle: travel = StepCircle(serpent, dt); break;
    case SerpentArenaMove::Down: StepDown(serpent, dt, tick); break;
    case SerpentArenaMove::Flee: StepFlee(serpent, dt); break;
    }
    if (arena.move != SerpentArenaMove::Circle) {
        SerpentSway::Follow(serpent);
        travel = serpent.state.headForward;
    }
    // 体の動き（波・のけぞり・見る向き・傾き）。当たりの球は、波を重ねた背骨に置く。
    const bool watch = hasPlayer && arena.move != SerpentArenaMove::Flee &&
                       Length(Difference(view.center, serpent.state.headPosition)) <= serpent.swayWatchRange;
    SerpentSway::Apply(serpent, travel, watch, view.center, dt);
    PublishTargets(object, serpent, tick);
    PlaceObject(object, serpent);
    Trace(serpent, tick);
    SerpentSway::Trace(serpent, tick);
}

void Leave(HIKARI::ObjectView object) { ShotTargets::Withdraw(object.GetHandle().value); }

bool Defeated(const Serpent& serpent) {
    return serpent.state.mode == SerpentMode::Arena && serpent.arena.move == SerpentArenaMove::Flee;
}

void Empty(Serpent& serpent, uint64_t tick) {
    if (serpent.state.mode != SerpentMode::Arena || serpent.arena.move == SerpentArenaMove::Flee)
        return;
    Log(serpent, "Empty", tick);
    EnterFlee(serpent, tick);
}

float HealthFraction(const Serpent& serpent) {
    const SerpentArenaRuntime& arena = serpent.arena;
    if (serpent.state.mode != SerpentMode::Arena || arena.maxHealth <= 0.0f)
        return 1.0f;
    return VectorMath::Clamp01(arena.health / arena.maxHealth);
}

const char* MoveName(SerpentArenaMove move) {
    switch (move) {
    case SerpentArenaMove::Circle: return "Circle";
    case SerpentArenaMove::Down: return "Down";
    case SerpentArenaMove::Flee: return "Flee";
    }
    return "Unknown";
}

} // namespace Project_TD2_2::SerpentArena
