#include "SerpentRules.h"

#include <algorithm>
#include <cmath>

#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdRules.h"
#include "SerpentAbsorb.h"
#include "SerpentArena.h"
#include "SerpentAttacks.h"
#include "SerpentChaseRules.h"
#include "SerpentMotion.h"
#include "SerpentPath.h"

namespace Project_TD2_2 {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// ひょうたんの吸い込みを、技の煙の域へも届ける残り tick（毎 tick 入れ直す。入れ直さなくなって、これだけ経つと切れる）。
constexpr int kSerpentMistTicks = 30;

void LogMode(const Serpent& serpent, SerpentMode from, const char* why, uint64_t tick) {
    const SerpentState& state = serpent.state;
    const Vec3& head = state.headPosition;
    const Vec3& forward = state.headForward;
    GameLog::InfoBounded<320>(
        "Serpent",
        "Mode tick=%llu from=%s to=%s why=%s head=(%.2f,%.2f,%.2f) forward=(%.3f,%.3f,%.3f) speed=%.2f "
        "length=%.2f script=%.3f",
        static_cast<unsigned long long>(tick), SerpentRules::ModeName(from), SerpentRules::ModeName(state.mode), why,
        static_cast<double>(head.x), static_cast<double>(head.y), static_cast<double>(head.z),
        static_cast<double>(forward.x), static_cast<double>(forward.y), static_cast<double>(forward.z),
        static_cast<double>(state.speed), static_cast<double>(state.bodyLength),
        static_cast<double>(serpent.scriptSeconds));
}

void Trace(const Serpent& serpent, const SerpentPlayerView& view, uint64_t tick) {
    if (!TraceInterval::Due(serpent.traceEveryFrames, tick))
        return;
    const SerpentState& state = serpent.state;
    const SerpentChaseRuntime& chase = serpent.chase;
    const SerpentAttackRuntime& attack = serpent.attack;
    const float smoke = view.gourd != nullptr ? GourdRules::GetSmoke(*view.gourd) : -1.0f;
    GameLog::InfoBounded<640>(
        "Serpent",
        "Trace tick=%llu mode=%s modeSeconds=%.3f script=%.3f head=(%.2f,%.2f,%.2f) forward=(%.3f,%.3f,%.3f) "
        "speed=%.2f target=%.2f distance=%.2f returning=%d stage=%d flee=%.2f rail=%d at=(%.2f,%.2f) walls=%d "
        "playerSpeed=%.2f length=%.2f spine=%zu smoke=%.2f riding=%d boost=%d charge=%.2f presence=%.2f "
        "bolts=%d/%d mists=%d/%d/%d/%d slow=%.2f force=%d",
        static_cast<unsigned long long>(tick), SerpentRules::ModeName(state.mode),
        static_cast<double>(serpent.modeSeconds), static_cast<double>(serpent.scriptSeconds),
        static_cast<double>(state.headPosition.x), static_cast<double>(state.headPosition.y),
        static_cast<double>(state.headPosition.z), static_cast<double>(state.headForward.x),
        static_cast<double>(state.headForward.y), static_cast<double>(state.headForward.z),
        static_cast<double>(state.speed), static_cast<double>(chase.targetSpeed), static_cast<double>(chase.distance),
        static_cast<int>(chase.returning), static_cast<int>(chase.stage), static_cast<double>(chase.fleeSpeed),
        static_cast<int>(chase.railKnown), static_cast<double>(chase.playerX), static_cast<double>(chase.playerY),
        static_cast<int>(chase.wallsLatched), static_cast<double>(VectorMath::Length(chase.playerVelocity)),
        static_cast<double>(state.bodyLength), state.spineCount, static_cast<double>(smoke),
        static_cast<int>(view.riding), static_cast<int>(view.boosting), static_cast<double>(state.charge),
        static_cast<double>(state.presence), attack.boltsHit, attack.boltsFired, attack.mistsAbsorbed,
        attack.mistsBurst, attack.mistsFaded, attack.mistsSpawned, static_cast<double>(attack.slowScale),
        static_cast<int>(chase.forcing));
}

} // namespace

void SerpentRules::SetStage(Serpent& serpent, Vec3 origin, float yaw) {
    serpent.stageOrigin = origin;
    serpent.stageYaw = yaw;
    serpent.stageKnown = true;
}

void SerpentRules::BeginScripted(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick) {
    const SerpentMode from = serpent.state.mode;
    SerpentPath::Load(world, serpent, tick);
    SerpentState& state = serpent.state;
    state = {};
    state.mode = SerpentMode::Scripted;
    state.presence = 1.0f;
    state.bodyRadius = serpent.bodyRadius;
    const SerpentPath::Sample start = SerpentPath::At(serpent, 0.0f);
    state.headPosition = start.position;
    state.headForward = VectorMath::Normalize(start.velocity, {0.0f, 1.0f, 0.0f});
    // 上の向き：場の内（舞台の +Z）を、前の向きと直角にしたもの。
    const Vec3 inward = VectorMath::RotateY({0.0f, 0.0f, 1.0f}, serpent.stageYaw);
    state.headUp = VectorMath::Normalize(
        VectorMath::Difference(inward,
                               VectorMath::Scale(state.headForward, VectorMath::Dot(inward, state.headForward))),
        {0.0f, 1.0f, 0.0f});
    state.speed = VectorMath::Length(start.velocity);
    state.bodySpeed = state.speed;
    serpent.modeSeconds = 0.0f;
    serpent.clock = 0.0f;
    serpent.scriptSeconds = 0.0f;
    serpent.scriptClockTicks = 0;
    serpent.scriptClockKnown = false;
    serpent.lengthCap = serpent.showLength;
    serpent.chase = {};
    SerpentAttacks::Reset(serpent);
    SerpentMotion::ResetTrail(serpent);
    SerpentMotion::SetHead(serpent, state.headPosition, start.velocity, 0.0f);
    LogMode(serpent, from, "erupt", tick);
}

void SerpentRules::Roar(Serpent& serpent, uint64_t tick) {
    serpent.state.roarSeconds = 0.0f;
    GameLog::InfoBounded<128>("Serpent", "Roar tick=%llu mode=%s", static_cast<unsigned long long>(tick),
                              ModeName(serpent.state.mode));
}

void SerpentRules::Glare(Serpent& serpent, uint64_t tick) {
    serpent.state.glareSeconds = 0.0f;
    GameLog::InfoBounded<128>("Serpent", "Glare tick=%llu mode=%s", static_cast<unsigned long long>(tick),
                              ModeName(serpent.state.mode));
}

void SerpentRules::ShowBolt(Serpent& serpent, uint64_t tick) {
    serpent.state.showBoltSeconds = 0.0f;
    GameLog::InfoBounded<128>("Serpent", "ShowBolt tick=%llu mode=%s", static_cast<unsigned long long>(tick),
                              ModeName(serpent.state.mode));
}

void SerpentRules::BeginChase(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick, float jumpSeconds) {
    const SerpentMode from = serpent.state.mode;
    // 現れる拍を見ずに来た時も、崖の下から現れさせ、決まった道筋を（秒が無ければ表の終わりまで）進めてから。
    if (from == SerpentMode::Hidden) {
        BeginScripted(world, serpent, tick);
        if (jumpSeconds < 0.0f)
            jumpSeconds = SerpentPath::EndSeconds(serpent);
    }
    if (jumpSeconds >= 0.0f)
        SerpentMotion::JumpScripted(serpent, jumpSeconds);
    const SerpentPlayerView view = SerpentChaseRules::CollectPlayer(world, serpent, 0.0f);
    SerpentChaseRules::Begin(serpent, view);
    serpent.state.mode = SerpentMode::Chase;
    serpent.modeSeconds = 0.0f;
    LogMode(serpent, from, jumpSeconds >= 0.0f ? "settle-jump" : "settle", tick);
    GameLog::InfoBounded<256>("Serpent", "ChaseBegin tick=%llu loopLength=%.1f dir=%d returning=%d distance=%.2f",
                              static_cast<unsigned long long>(tick), static_cast<double>(serpent.chase.loopLength),
                              serpent.chase.direction, static_cast<int>(serpent.chase.returning),
                              static_cast<double>(view.player != nullptr ? VectorMath::Length(VectorMath::Difference(
                                                                               view.center, serpent.state.headPosition))
                                                                         : -1.0f));
}

void SerpentRules::BeginArena(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick, float jumpSeconds) {
    const SerpentMode from = serpent.state.mode;
    if (from == SerpentMode::Hidden) {
        BeginScripted(world, serpent, tick);
        if (jumpSeconds < 0.0f)
            jumpSeconds = SerpentPath::EndSeconds(serpent);
    }
    if (jumpSeconds >= 0.0f)
        SerpentMotion::JumpScripted(serpent, jumpSeconds);
    SerpentArena::Begin(serpent);
    serpent.state.mode = SerpentMode::Arena;
    serpent.modeSeconds = 0.0f;
    LogMode(serpent, from, jumpSeconds >= 0.0f ? "fight-jump" : "fight", tick);
}

void SerpentRules::PrepareAbsorb(Serpent& serpent, Vec3 mouth, Vec3 axis, uint64_t tick) {
    if (serpent.state.mode == SerpentMode::Hidden || serpent.state.mode == SerpentMode::Absorbed)
        return;
    SerpentAbsorb::Prepare(serpent, mouth, axis);
    GameLog::InfoBounded<160>("Serpent", "AbsorbPrepare tick=%llu mouth=(%.2f,%.2f,%.2f)",
                              static_cast<unsigned long long>(tick), static_cast<double>(mouth.x),
                              static_cast<double>(mouth.y), static_cast<double>(mouth.z));
}

void SerpentRules::BeginAbsorb(Serpent& serpent, Vec3 mouth, Vec3 axis, uint64_t tick) {
    const SerpentMode from = serpent.state.mode;
    if (from == SerpentMode::Hidden || from == SerpentMode::Absorbed || serpent.state.spineCount < 2)
        return;
    SerpentAttacks::Reset(serpent);
    const Vec3 tail = serpent.state.spine[serpent.state.spineCount - 1].position;
    const Vec3 middle = serpent.state.spine[serpent.state.spineCount / 2].position;
    GameLog::InfoBounded<200>("Serpent", "AbsorbTail tail=(%.2f,%.2f,%.2f) middle=(%.2f,%.2f,%.2f)",
                              static_cast<double>(tail.x), static_cast<double>(tail.y), static_cast<double>(tail.z),
                              static_cast<double>(middle.x), static_cast<double>(middle.y),
                              static_cast<double>(middle.z));
    SerpentAbsorb::Begin(serpent, mouth, axis);
    serpent.modeSeconds = 0.0f;
    LogMode(serpent, from, "absorb", tick);
    GameLog::InfoBounded<256>("Serpent", "AbsorbBegin tick=%llu mouth=(%.2f,%.2f,%.2f) path=%.1f funnel=%.1f body=%.1f",
                              static_cast<unsigned long long>(tick), static_cast<double>(mouth.x),
                              static_cast<double>(mouth.y), static_cast<double>(mouth.z),
                              static_cast<double>(serpent.absorb.total), static_cast<double>(serpent.absorb.funnelArc),
                              static_cast<double>(serpent.absorb.length));
}

void SerpentRules::BeginStaged(Serpent& serpent, uint64_t tick) {
    const SerpentMode from = serpent.state.mode;
    if (from == SerpentMode::Hidden || from == SerpentMode::Absorbed || from == SerpentMode::Staged)
        return;
    SerpentAttacks::Reset(serpent);
    serpent.state.mode = SerpentMode::Staged;
    serpent.modeSeconds = 0.0f;
    LogMode(serpent, from, "ending", tick);
}

void SerpentRules::StepStaged(Serpent& serpent, Vec3 position, Vec3 velocity, float dt) {
    if (serpent.state.mode != SerpentMode::Staged)
        return;
    SerpentMotion::SetHead(serpent, position, velocity, dt);
}

void SerpentRules::Vanish(Serpent& serpent, uint64_t tick) {
    const SerpentMode from = serpent.state.mode;
    if (from == SerpentMode::Hidden)
        return;
    SerpentAttacks::Reset(serpent);
    SerpentState& state = serpent.state;
    state.mode = SerpentMode::Hidden;
    state.presence = 0.0f;
    state.absorbOpen = false;
    state.absorbSurge = 0.0f;
    serpent.modeSeconds = 0.0f;
    LogMode(serpent, from, "vanish", tick);
}

void SerpentRules::SyncScriptClock(Serpent& serpent, float seconds, float rate) {
    serpent.scriptTarget = seconds;
    serpent.scriptRate = std::max(0.0f, rate);
    serpent.scriptClockTicks = 2;
}

const char* SerpentRules::ModeName(SerpentMode mode) {
    switch (mode) {
    case SerpentMode::Hidden: return "Hidden";
    case SerpentMode::Scripted: return "Scripted";
    case SerpentMode::Chase: return "Chase";
    case SerpentMode::Absorbed: return "Absorbed";
    case SerpentMode::Staged: return "Staged";
    case SerpentMode::Arena: return "Arena";
    }
    return "Unknown";
}

void SerpentSystem::FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlayingFixed(frame))
        return;
    const float dt = frame.fixedDt;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView object, Serpent& serpent) {
        ++serpent.tick;
        SerpentState& state = serpent.state;
        // 見た目の補いの始まり（前の tick の終わりの状態）。
        serpent.drawnFrom = state;
        serpent.drawnFromValid = true;
        // 頭の見る向きは、書く動き（島の上の戦い）の tick だけ使う。
        state.faceOwn = false;
        // 島の上の戦いの外では、弾の当たりの球を出さない。
        if (state.mode != SerpentMode::Arena)
            SerpentArena::Leave(object);
        if (state.mode == SerpentMode::Hidden)
            return;
        serpent.modeSeconds += dt;
        serpent.clock += dt;
        if (state.roarSeconds >= 0.0f)
            state.roarSeconds += dt;
        if (state.glareSeconds >= 0.0f)
            state.glareSeconds += dt;
        if (state.showBoltSeconds >= 0.0f)
            state.showBoltSeconds += dt;
        SerpentPlayerView view = SerpentChaseRules::CollectPlayer(world, serpent, dt);
        // 島の上の戦いと追跡戦の間：ひょうたんの吸い込みを、技の煙の域（場の霧とは別の通り道）へも届ける。
        if (view.gourd != nullptr && (state.mode == SerpentMode::Arena || state.mode == SerpentMode::Chase))
            view.gourd->serpentMistTicks = kSerpentMistTicks;
        if (state.mode == SerpentMode::Scripted) {
            SerpentMotion::StepScripted(serpent, dt);
        } else if (state.mode == SerpentMode::Staged) {
            // 頭は締めの演出（ボスの tick の中）が置いた。ここでは演出の雷だけを進める。
            SerpentAttacks::StepShow(serpent, dt, frame.fixedTickIndex);
        } else if (state.mode == SerpentMode::Arena) {
            SerpentArena::Step(world, object, serpent, view, dt, frame.fixedTickIndex);
        } else if (state.mode == SerpentMode::Absorbed) {
            const bool wasDone = SerpentAbsorb::Done(serpent);
            SerpentAbsorb::Step(serpent, dt);
            if (TraceInterval::Due(serpent.traceEveryFrames, frame.fixedTickIndex))
                GameLog::InfoBounded<160>("Serpent", "AbsorbStep tick=%llu head=%.2f speed=%.2f surge=%.3f",
                                          static_cast<unsigned long long>(frame.fixedTickIndex),
                                          static_cast<double>(serpent.absorb.headArc), static_cast<double>(state.speed),
                                          static_cast<double>(state.absorbSurge));
            if (!wasDone && SerpentAbsorb::Done(serpent))
                GameLog::InfoBounded<128>("Serpent", "AbsorbDone tick=%llu seconds=%.3f",
                                          static_cast<unsigned long long>(frame.fixedTickIndex),
                                          static_cast<double>(serpent.absorb.seconds));
        } else {
            SerpentChaseRules::Step(serpent, view, dt, frame.fixedTickIndex);
        }
        Trace(serpent, view, frame.fixedTickIndex);
    });
}

} // namespace Project_TD2_2
