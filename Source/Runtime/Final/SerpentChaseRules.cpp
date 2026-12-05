#include "SerpentChaseRules.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdRules.h"
#include "../Player/PlayerRules.h"
#include "SerpentAttacks.h"
#include "SerpentMotion.h"
#include "SerpentRail.h"

namespace Project_TD2_2::SerpentChaseRules {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 外からの制限を入れる tick の数（入れた tick と、使う側の次の tick に届く）。
constexpr int kLimitTicks = 2;
// 測った速度がこれより速ければ、瞬間移動として前の速度のまま (m/秒)。
constexpr float kTeleportSpeed = 300.0f;
// 空気の壁の中にいると見る、壁からの余裕 (m)。
constexpr float kInsideMargin = 2.0f;
// 追う段に入ってからこの秒は、頭に届いても追い付いたと数えない（追跡戦の始めに、頭のそばにいただけの時）。
constexpr float kCatchGraceSeconds = 3.0f;

const char* StageName(SerpentChaseStage stage) {
    switch (stage) {
    case SerpentChaseStage::Opening: return "Opening";
    case SerpentChaseStage::Running: return "Running";
    case SerpentChaseStage::Caught: return "Caught";
    }
    return "Unknown";
}

// 雲が空気の壁の中（壁から少しの余裕まで）にいるか。島から大蛇の道筋へ飛んで来る途中は偽。
bool InsideWalls(const Serpent& serpent) {
    const SerpentChaseRuntime& chase = serpent.chase;
    return chase.railKnown && std::fabs(chase.playerX) <= serpent.wallHalfWidth + kInsideMargin &&
           chase.playerY <= serpent.wallUp + kInsideMargin && chase.playerY >= -serpent.wallDown - kInsideMargin;
}

void EnterStage(Serpent& serpent, SerpentChaseStage stage, uint64_t tick) {
    SerpentChaseRuntime& chase = serpent.chase;
    GameLog::InfoBounded<200>("Serpent", "ChaseStage tick=%llu from=%s to=%s seconds=%.3f flee=%.2f distance=%.2f",
                              static_cast<unsigned long long>(tick), StageName(chase.stage), StageName(stage),
                              static_cast<double>(chase.seconds), static_cast<double>(chase.fleeSpeed),
                              static_cast<double>(chase.distance));
    chase.stage = stage;
    chase.stageSeconds = 0.0f;
}

// 追う段：時間で、逃げる速さの上限を下げていく（疲れ。霧の塊を吸われた時と雷を当てた時の分は、攻撃の規則が足し
// 引きする）。プレイヤーが付いて来ていなくても下げる（追跡戦は仕上げの見せ場で、腕に寄らず決まった長さで終わらせる）。
void StepTire(Serpent& serpent, float dt) {
    SerpentChaseRuntime& chase = serpent.chase;
    const float low = std::min(serpent.chaseFleeSpeedEnd, serpent.chaseFleeSpeedStart);
    const float high = std::max(serpent.chaseFleeSpeedEnd, serpent.chaseFleeSpeedStart);
    chase.fleeSpeed -= (high - low) / std::max(serpent.chaseTireSeconds, 1.0f) * dt;
    chase.fleeSpeed = std::clamp(chase.fleeSpeed, low, high);
}

// 追う段が長引いた：逃げるのをやめて、大蛇の方からプレイヤーへ向かわせる（止まっている・離れて行くプレイヤーでも
// 終わる）。プレイヤーの前へ戻る途中なら、それもやめる。
void BeginForce(Serpent& serpent, uint64_t tick) {
    SerpentChaseRuntime& chase = serpent.chase;
    chase.forcing = true;
    chase.returning = false;
    GameLog::InfoBounded<160>("Serpent", "ChaseForce tick=%llu seconds=%.3f distance=%.2f",
                              static_cast<unsigned long long>(tick), static_cast<double>(chase.seconds),
                              static_cast<double>(chase.distance));
}

// 段を進める：始めは、雲に乗って大蛇へ付いて来たら（来なくても、決めた秒がたったら）追う段へ。追う段は、頭へ
// 届いたら、追い付いた（勝ち）。追い付いた後は、大蛇を消していく。空気の壁は、雲が一度その中へ入ってから掛ける。
void StepStage(Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentChaseRuntime& chase = serpent.chase;
    chase.stageSeconds += dt;
    switch (chase.stage) {
    case SerpentChaseStage::Opening:
        if ((Following(serpent, view) && !chase.returning) || chase.stageSeconds >= serpent.chaseOpeningMaxSeconds)
            EnterStage(serpent, SerpentChaseStage::Running, tick);
        return;
    case SerpentChaseStage::Running:
        chase.wallsLatched = chase.wallsLatched || InsideWalls(serpent);
        StepTire(serpent, dt);
        if (!chase.forcing && view.player != nullptr && chase.stageSeconds >= serpent.chaseForceSeconds)
            BeginForce(serpent, tick);
        if (view.riding && chase.stageSeconds >= kCatchGraceSeconds && chase.distance <= serpent.chaseCatchDistance) {
            EnterStage(serpent, SerpentChaseStage::Caught, tick);
            // 向かって来ていた時も、ここでやめる（消えていく間は、下限の速さで輪へ戻る。プレイヤーの周りを回り続けない）。
            chase.forcing = false;
            // 出ている攻撃を消し、頭へ雷を落として、吠える（見た目が頭の光に使う）。
            SerpentAttacks::Reset(serpent);
            SerpentAttacks::StrikeHead(serpent, tick);
            serpent.state.roarSeconds = 0.0f;
        }
        return;
    case SerpentChaseStage::Caught:
        serpent.state.presence =
            1.0f - VectorMath::Smoothstep(chase.stageSeconds / std::max(serpent.chaseCaughtFadeSeconds, 0.01f));
        return;
    }
}

// 筋斗雲とひょうたんへ、この tick の決まりを入れる（入れ直さなければ切れる）：被弾の遅れ・空気の壁・乗ったまま
// 吸える。飛び方とカメラは、ふだんの筋斗雲のまま。
void ApplyLimits(Serpent& serpent, SerpentPlayerView& view, float dt) {
    SerpentAttackRuntime& attack = serpent.attack;
    const SerpentChaseRuntime& chase = serpent.chase;
    attack.slowLeft = std::max(0.0f, attack.slowLeft - dt);
    if (attack.slowLeft <= 0.0f)
        attack.slowScale = 1.0f;
    if (view.gourd != nullptr)
        view.gourd->rideAbsorbTicks = kLimitTicks;
    if (view.mount == nullptr)
        return;
    CloudMountExternal external;
    external.speedScale = attack.slowScale;
    // 第 3 段階の間は、雲から降りられない。
    external.blockDismount = true;
    external.ticks = kLimitTicks;
    if (chase.railKnown && chase.wallsLatched) {
        const SerpentRail::Frame frame = SerpentRail::At(serpent, chase.playerArc);
        CloudMountWalls& walls = external.walls;
        walls.active = true;
        walls.center = frame.center;
        walls.right = frame.right;
        walls.halfWidth = serpent.wallHalfWidth;
        walls.up = serpent.wallUp;
        walls.down = serpent.wallDown;
        walls.softMeters = serpent.wallSoftMeters;
        walls.returnSpeed = serpent.wallReturnSpeed;
    }
    view.mount->external = external;
}

} // namespace

SerpentPlayerView CollectPlayer(HIKARI::WorldView& world, Serpent& serpent, float dt) {
    (void)world;
    SerpentPlayerView view;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        HIKARI::GameProjectTransform transform{};
        if (view.player != nullptr || !object.GetWorldTransform(transform))
            return;
        view.object = object.GetHandle();
        view.player = &player;
        view.mount = ComponentLookup::GameOnObject<CloudMount>(object);
        view.center = transform.position;
        view.riding = PlayerRules::IsRiding(player);
        view.boosting = view.mount != nullptr && view.mount->flight.boosting;
    });
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        if (view.gourd == nullptr && view.player != nullptr &&
            HIKARI::Extend::ObjectOf(gourd.player).GetHandle().value == view.object.value)
            view.gourd = &gourd;
    });
    SerpentChaseRuntime& chase = serpent.chase;
    // dt が 0（段階の切り替えの中で見るだけ）の時は、測った速度も前の位置も変えない。
    if (dt <= 0.0f) {
        view.velocity = chase.playerVelocity;
        return view;
    }
    if (view.player == nullptr) {
        chase.lastPlayerKnown = false;
        return view;
    }
    if (chase.lastPlayerKnown) {
        const Vec3 velocity = VectorMath::Scale(VectorMath::Difference(view.center, chase.lastPlayer), 1.0f / dt);
        if (VectorMath::Length(velocity) <= kTeleportSpeed)
            chase.playerVelocity = velocity;
    }
    chase.lastPlayer = view.center;
    chase.lastPlayerKnown = true;
    view.velocity = chase.playerVelocity;
    return view;
}

void Begin(Serpent& serpent, const SerpentPlayerView& view) {
    // プレイヤーの速度の測り始めは残す（輪を作り直しても、前の tick の位置は使える）。
    const Vec3 lastPlayer = serpent.chase.lastPlayer;
    const bool lastKnown = serpent.chase.lastPlayerKnown;
    const Vec3 playerVelocity = serpent.chase.playerVelocity;
    SerpentMotion::BeginChase(serpent, view.center, view.player != nullptr);
    serpent.chase.lastPlayer = lastPlayer;
    serpent.chase.lastPlayerKnown = lastKnown;
    serpent.chase.playerVelocity = playerVelocity;
    SerpentAttacks::Reset(serpent);
}

void Step(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick) {
    const SerpentState& state = serpent.state;
    SerpentRail::Locate(serpent, view);
    StepStage(serpent, view, dt, tick);
    // プレイヤーがいなければ、頭の後ろの保つ距離の所を追う相手にする（下限の速さで輪を回る）。
    const Vec3 player =
        view.player != nullptr
            ? view.center
            : VectorMath::Add(state.headPosition,
                              VectorMath::Scale(state.headForward, -SerpentMotion::KeepDistance(serpent)));
    SerpentMotion::StepChase(serpent, player, dt, tick);
    SerpentAttacks::Step(serpent, view, dt, tick);
    ApplyLimits(serpent, view, dt);
}

bool Following(const Serpent& serpent, const SerpentPlayerView& view) {
    const SerpentChaseRuntime& chase = serpent.chase;
    return view.player != nullptr && view.riding && chase.distance >= 0.0f &&
           chase.distance <= SerpentMotion::KeepDistance(serpent) + serpent.chaseFollowSlack;
}

float CaughtSeconds(const Serpent& serpent) {
    return serpent.state.mode == SerpentMode::Chase && serpent.chase.stage == SerpentChaseStage::Caught
               ? serpent.chase.stageSeconds
               : -1.0f;
}

float Progress(const Serpent& serpent) {
    const SerpentChaseRuntime& chase = serpent.chase;
    return chase.stage == SerpentChaseStage::Opening ? 0.0f : SerpentMotion::FleeProgress(serpent);
}

} // namespace Project_TD2_2::SerpentChaseRules
