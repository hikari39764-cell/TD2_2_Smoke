#include "SerpentArena.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "../Common/GameLog.h"
#include "../Common/ShotTargets.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "../Common/GameSound.h"
#include "../Player/Feedback.h"
#include "../Player/PlayerRules.h"
#include "SerpentAttacks.h"
#include "SerpentGround.h"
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
const Vec3 kUp{0.0f, 1.0f, 0.0f};
// 巻き付き。頭の道は、始めから終わりまで速さと向きが跳ばないようにつなぐ：
// 天へ伸びる間に向きを変える速さの倍率と、変え始めの立ち上がり (秒)。伸び切る前のこの秒は、回る向きへ弧を描いて倒れ込む
// （その時の下向きの割合）。伸びる速さの上限より速い時に、落としていく強さ (m/秒²)。
constexpr float kCoilTurnScale = 3.0f;
constexpr float kCoilTurnInSeconds = 0.35f;
constexpr float kCoilCrestSeconds = 0.65f;
constexpr float kCoilCrestDown = 0.25f;
constexpr float kCoilRiseBrake = 120.0f;
// 螺旋：倒れ込んだ勢いから螺旋へ入る秒と、距離・高さの寄せ方（0 で一定の速さ、1 でなめらかに出入り）。
constexpr float kCoilEntrySeconds = 1.2f;
constexpr float kCoilEaseShare = 1.0f;
constexpr float kCoilDropEaseShare = 0.75f;
// 叩きつけるこの秒前から、見た目へ、もうすぐ叩きつけると知らせる。
constexpr float kCoilLandingSeconds = 1.3f;
// 叩きつけた後：輪に沿って地を滑る秒、滑りの行き着く速さ (m/秒) とそこへ寄る時定数 (秒)、落ちてきた勢いが消える時定数、
// 頭を載せる高さ（coilSlamHeight より沈める m）とそこへ寄る時定数、地面の高さを追う時定数。
constexpr float kCoilSlideSeconds = 0.5f;
constexpr float kCoilSlideSpeed = 22.0f;
constexpr float kCoilSlideSpeedSeconds = 0.5f;
constexpr float kCoilSlideFallSeconds = 0.06f;
constexpr float kCoilSlideSink = 0.6f;
constexpr float kCoilSlideHeightSeconds = 0.2f;
constexpr float kCoilSlideGroundSeconds = 0.25f;
// 叩きつけた瞬間に巻き上げる土煙の大きさ（1 で実寸）と、地を滑る間に頭の下から巻き上げる間の秒・
// 大きさ。
constexpr float kCoilSlamDustScale = 1.0f;
constexpr float kCoilSlideDustSeconds = 0.17f;
constexpr float kCoilSlideDustScale = 0.55f;
// 首をもたげて吠える所へ着くまでの秒と、その所（滑り終えた所から、滑る向きへ m）。頭がプレイヤーへ向き直る速さ（度/秒）と、
// その立ち上がり (秒)。
constexpr float kCoilRearSeconds = 1.0f;
constexpr float kCoilRearAhead = 9.0f;
constexpr float kCoilRearTurnDegrees = 150.0f;
constexpr float kCoilRearTurnInSeconds = 0.35f;
// 吠える間の顔の向き：プレイヤーの方（水平 1）に対する、上への傾き。頭を反らすので、プレイヤーの側からは、喉と、口の線の火が
// 見上げる形で見える（見下ろす向きのまま正面から見ると、燃える目が頭の上の 2 つの玉に見えて、怖くない）。吠えてからこの秒が
// 経ったら、プレイヤーを見下ろす。
constexpr float kCoilRoarSkyward = 0.3f;
constexpr float kCoilRoarHoldSeconds = 0.7f;
// 吠える時に頭を突き出す長さ (m) と秒、引いて収まる割合と秒。
constexpr float kCoilRoarThrust = 3.2f;
constexpr float kCoilRoarThrustSeconds = 0.22f;
constexpr float kCoilRoarSettle = 0.45f;
constexpr float kCoilRoarSettleSeconds = 1.1f;
// 吠えた後、頭がゆっくり揺れる幅（横・縦 m）と 1 往復の秒、揺れが入り切る秒。
constexpr float kCoilSwaySide = 1.3f;
constexpr float kCoilSwayUp = 0.5f;
constexpr float kCoilSwaySeconds = 2.8f;
constexpr float kCoilSwayInSeconds = 1.2f;
// 叩きつけの後に首をもたげる時：首にする長さ (m)、首を上へ起こす量（頭の後ろの取っ手。SerpentMotion::PoseHead の lift）、
// 起こし切るまでの秒。
constexpr float kCoilNeckMeters = 30.0f;
constexpr float kCoilNeckLift = 0.6f;
constexpr float kCoilNeckSeconds = 0.7f;
// 叩きつけた時、輪の外にいるプレイヤーを押し込む速さ（m/s）と、その時間の下限・上限（フレーム）。一瞬で飛ばさず、
// 気流に流されて見える速さにする。
constexpr float kSlamPushSpeed = 20.0f;
constexpr int kSlamPushMinFrames = 12;
constexpr int kSlamPushMaxFrames = 120;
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
// 隙の度合いを上げる秒と、下げる秒。頭への命中の所：頭の中心から撃った側へ、頭の当たりの半径のこの割合。
constexpr float kExposeInSeconds = 0.3f;
constexpr float kExposeOutSeconds = 0.6f;
constexpr float kHitFaceShare = 0.7f;
// 頭の火の強さ：外周を回る間、技へ向かう間、出し切った後、崩れている間。狙いへ寄せる秒。
constexpr float kFireIdle = 0.35f;
constexpr float kFireAlert = 0.55f;
constexpr float kFireSpent = 0.22f;
constexpr float kFireTug = 0.65f;
constexpr float kFireDown = 0.1f;
constexpr float kFireSeconds = 0.25f;
// 強い弾を受けた直後に、頭の火へ足す分（燃え上がりが 1 の時）。
constexpr float kHitFlareFire = 0.45f;
// 予備の間の燃え上がりを上げ切る秒と下げ切る秒、突きの勢いを上げ切る秒と下げ切る秒。
constexpr float kWindupInSeconds = 0.25f;
constexpr float kWindupOutSeconds = 0.3f;
constexpr float kRushInSeconds = 0.06f;
constexpr float kRushOutSeconds = 0.25f;
// 続く地鳴りが追い付く秒。
constexpr float kTremorSeconds = 0.08f;
// 強い弾を当てた後のゆっくりの出どころと優先度（SerpentGround の止め 322 より下、プレイヤーの食らい 300 より上）と、
// 胴に当たった時の長さの割合。
constexpr uint64_t kSlowSource = 0x5444325318ull;
constexpr int kSlowPriority = 318;
constexpr float kBodySlowShare = 0.6f;
// 落雷を呼ぶ間に、頭が空を仰ぐ傾き（水平 1 に対する上）。
constexpr float kCallSkyTilt = 0.9f;

float AngleOf(const Serpent& serpent, Vec3 point) {
    return std::atan2(point.z - serpent.arenaCenterZ, point.x - serpent.arenaCenterX);
}

Vec3 Flat(Vec3 value) { return {value.x, 0.0f, value.z}; }

// xz の所の地面の高さ（above の上から下へ探す。見つからなければ fallback）。ignore はプレイヤーの物体。
float ProbeGround(HIKARI::WorldView& world, float x, float z, float above, float fallback, uint64_t ignore) {
    HIKARI::GameProjectPhysicsRaycastQuery query{};
    query.origin = {x, above + kGroundProbeAbove, z};
    query.direction = {0.0f, -1.0f, 0.0f};
    query.maxDistance = kGroundProbeReach;
    query.filter.includeTriggers = 0;
    query.filter.ignoredObjectHandle = ignore;
    HIKARI::GameProjectPhysicsHit hit{};
    if (world.GetPhysicsQueries().Raycast(query, hit) && std::isfinite(hit.position.y))
        return hit.position.y;
    return fallback;
}

// 回る外周の半径（巻き付いた後は輪）。
float CircleRadius(const Serpent& serpent) {
    return serpent.arena.coiled ? serpent.coilRadius : serpent.arenaRadius;
}

// 外周の上の点：中心からの角度 angle、外周の上の道のり s（うねりの位相）。高さは base にうねりを足した所。
Vec3 RingPoint(const Serpent& serpent, float angle, float s, float base) {
    const bool coiled = serpent.arena.coiled;
    const float weave = (coiled ? serpent.coilWeaveMeters : serpent.arenaWeaveMeters) *
                        std::sin(VectorMath::kTau * s / std::max(serpent.arenaWeaveWavelength, 1.0f));
    const float bob = (coiled ? serpent.coilBobMeters : serpent.arenaBobMeters) *
                      std::sin(VectorMath::kTau * s / std::max(serpent.arenaBobWavelength, 1.0f) + kBobPhase);
    const float radius = std::max(1.0f, CircleRadius(serpent) + weave);
    return {serpent.arenaCenterX + radius * std::cos(angle), base + bob,
            serpent.arenaCenterZ + radius * std::sin(angle)};
}

// うねりの無い外周の円（高さ height）から、頭までの距離 (m)。
float RingOffset(const Serpent& serpent, Vec3 head, float height) {
    const float flat = std::hypot(head.x - serpent.arenaCenterX, head.z - serpent.arenaCenterZ);
    return std::hypot(flat - CircleRadius(serpent), head.y - height);
}

// 頭を position へ置く（速度は 1 tick の動きから）。
void HeadTo(Serpent& serpent, Vec3 position, float dt) {
    const Vec3 velocity = dt > 0.0f ? Scale(Difference(position, serpent.state.headPosition), 1.0f / dt) : Vec3{};
    SerpentMotion::SetHead(serpent, position, velocity, dt);
}

// なめらかな区間の、始まりから t 秒の所の位置。
Vec3 GlideAt(const SerpentGlide& glide, float t) {
    const float seconds = std::max(glide.seconds, 0.05f);
    const float u = VectorMath::Clamp01(t / seconds);
    const float uu = u * u;
    const float uuu = uu * u;
    return Add(Add(Scale(glide.from, 2.0f * uuu - 3.0f * uu + 1.0f),
                   Scale(glide.fromVelocity, (uuu - 2.0f * uu + u) * seconds)),
               Add(Scale(glide.to, 3.0f * uu - 2.0f * uuu), Scale(glide.toVelocity, (uuu - uu) * seconds)));
}

// 輪（外周）の上を回る向き（水平。長さ 1）。
Vec3 RingTangent(const Serpent& serpent, Vec3 at) {
    const float angle = AngleOf(serpent, at);
    const float direction = static_cast<float>(serpent.arena.direction);
    return {-std::sin(angle) * direction, 0.0f, std::cos(angle) * direction};
}

// 螺旋の上の、降り始めから t 秒の所。
Vec3 SpiralAt(const Serpent& serpent, float t) {
    const SerpentArenaRuntime& arena = serpent.arena;
    const float u = VectorMath::Clamp01(t / std::max(serpent.coilWrapSeconds, 0.1f));
    const float out = VectorMath::Lerp(u, VectorMath::Smoothstep(u), kCoilEaseShare);
    const float down = VectorMath::Lerp(u, VectorMath::Smoothstep(u), kCoilDropEaseShare);
    const float angle = arena.coilAngle + static_cast<float>(arena.direction) * arena.coilSweep * u;
    const float radius = VectorMath::Lerp(arena.coilStartRadius, serpent.coilRadius, out);
    return {serpent.arenaCenterX + radius * std::cos(angle), VectorMath::Lerp(arena.coilFrom.y, arena.coilFloor, down),
            serpent.arenaCenterZ + radius * std::sin(angle)};
}

// 頭を desired（長さ 1）へ回しながら、速さ speed（swayMaxSpeed まで）で 1 tick 進める。
void SteerAt(Serpent& serpent, Vec3 desired, float speed, float turnScale, float dt) {
    SerpentState& state = serpent.state;
    const float maxTurn = serpent.arenaTurnDegreesPerSecond * VectorMath::kRadiansPerDegree * turnScale * dt;
    const Vec3 forward =
        VectorMath::TurnAtMost(Normalize(state.headForward, {0.0f, 0.0f, 1.0f}), desired, maxTurn, kTiny);
    const Vec3 velocity = Scale(forward, std::clamp(speed, 0.0f, std::max(serpent.swayMaxSpeed, 0.0f)));
    SerpentMotion::SetHead(serpent, Add(state.headPosition, Scale(velocity, dt)), velocity, dt);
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

// 崩れ：頭がいた所から島の中心へ inward m 寄せた所の地面へ伏せる。
void EnterDown(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick, float inward) {
    SerpentArenaRuntime& arena = serpent.arena;
    const Vec3 head = serpent.state.headPosition;
    const Vec3 center{serpent.arenaCenterX, head.y, serpent.arenaCenterZ};
    const Vec3 toCenter = Normalize(Difference(center, {head.x, head.y, head.z}), {0.0f, 0.0f, 0.0f});
    const float flat = std::hypot(head.x - center.x, head.z - center.z);
    Vec3 at = Add(head, Scale(toCenter, std::min(std::max(inward, 0.0f), flat)));
    HIKARI::GameProjectPhysicsRaycastQuery query{};
    query.origin = {at.x, std::max(head.y, serpent.arenaHeight) + kGroundProbeAbove, at.z};
    query.direction = {0.0f, -1.0f, 0.0f};
    query.maxDistance = kGroundProbeReach;
    query.filter.includeTriggers = 0;
    HIKARI::GameProjectPhysicsHit hit{};
    const bool found = world.GetPhysicsQueries().Raycast(query, hit) && std::isfinite(hit.position.y);
    at.y = (found ? hit.position.y : serpent.arenaDownFallbackHeight) + serpent.arenaDownLift;
    arena.downAt = at;
    arena.downLanded = false;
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

// 隙（頭への命中が満額で効き、崩れの数えに入る間）：噛みつきが刺さってもがき、頭を抜いて立て直すまで・崩れ・
// ブレスを吐き終えた後・逆吸いで口を開けている間とその後。
bool Exposed(SerpentArenaMove move) {
    switch (move) {
    case SerpentArenaMove::Down:
    case SerpentArenaMove::BiteStuck:
    case SerpentArenaMove::BiteSlide:
    case SerpentArenaMove::BreathRecover:
    case SerpentArenaMove::ReverseInhale:
    case SerpentArenaMove::ReverseRecover: return true;
    default: return false;
    }
}

// 頭の火の強さの狙い：予備の間は進みに合わせて強まり（口の火が大きくなるのが、技の前触れ）、出し切ると弱まる。
float FireTarget(const Serpent& serpent) {
    const SerpentArenaRuntime& arena = serpent.arena;
    const auto ramp = [&arena](float seconds) {
        return VectorMath::Lerp(kFireAlert, 1.0f, VectorMath::Clamp01(arena.moveSeconds / std::max(seconds, 0.05f)));
    };
    switch (arena.move) {
    case SerpentArenaMove::Circle: {
        const float calling = SerpentGround::CircleFire(serpent);
        return calling >= 0.0f ? calling : kFireIdle;
    }
    case SerpentArenaMove::Down: return kFireDown;
    // 構えの半ばで燃え切る（よける合図を早く見せる）。
    case SerpentArenaMove::BiteCoil: return ramp(serpent.groundBiteCoilSeconds * 0.5f);
    case SerpentArenaMove::DashCoil: return ramp(serpent.dashCoilSeconds * 0.5f);
    case SerpentArenaMove::BreathRear: return ramp(serpent.breathRearSeconds);
    case SerpentArenaMove::ReverseOpen: return ramp(serpent.reverseOpenSeconds);
    case SerpentArenaMove::BiteLunge:
    case SerpentArenaMove::RoarFace:
    case SerpentArenaMove::Stare:
    case SerpentArenaMove::BreathSweep:
    case SerpentArenaMove::DashCross:
    case SerpentArenaMove::ReverseInhale:
    case SerpentArenaMove::CoilRise:
    case SerpentArenaMove::CoilWrap:
    case SerpentArenaMove::CoilSlam: return 1.0f;
    // 伏せてもがく間は、頭を引くたびに燃え上がる（止まった黒い塊に見せない）。
    case SerpentArenaMove::BiteStuck:
        return kFireSpent + kFireTug * VectorMath::Clamp01(serpent.ground.biteTug);
    case SerpentArenaMove::BreathRecover:
    case SerpentArenaMove::ReverseRecover: return kFireSpent;
    case SerpentArenaMove::BiteSlide: return kFireIdle;
    default: return kFireAlert;
    }
}

// 受け箱の当たり（と確かめ用の当たり）を HP と体勢へ入れる。
void TakeHits(HIKARI::WorldView& world, Serpent& serpent, HIKARI::ObjectView object, Vec3 shooter, float dt,
              uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    ShotTargets::Received received = ShotTargets::Take(object.GetHandle().value);
    if (arena.move == SerpentArenaMove::Flee)
        return;
    if (received.headHits + received.bodyHits > 0)
        GameLog::InfoBounded<200>(
            "Serpent", "ArenaShot tick=%llu head=%d body=%d headDamage=%.1f bodyDamage=%.1f strong=%d exposed=%d",
            static_cast<unsigned long long>(tick), received.headHits, received.bodyHits,
            static_cast<double>(received.headDamage), static_cast<double>(received.bodyDamage),
            static_cast<int>(received.strong), static_cast<int>(Exposed(arena.move)));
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
    // 巻き付きの間は効かない（演出の間。当たった弾は消える）。
    if (Coiling(arena.move) || arena.coilPending)
        return;
    // 隙の外の頭への命中は、威力が落ち、頭ものけぞらず、崩れの数えにも入らない（煙の体に吸われる）。
    const bool exposed = Exposed(arena.move);
    const bool headHit = received.headHits > 0;
    if (received.strong) {
        // 強い弾（目覚めた砲撃）は、頭でも胴でも、当たれば大蛇がひるむ：頭がのけぞって体を波が走り、短く止まって揺れ、
        // しばらく動きが遅くなり、体の火が燃え上がる（威力は、隙の外の頭と胴では落ちたまま）。火を吸った弾は、さらに強く。
        const float boost = received.fire ? std::max(serpent.feelFireHitScale, 1.0f) : 1.0f;
        SerpentSway::Kick(serpent, shooter,
                          (headHit ? serpent.feelStrongRecoilScale : serpent.feelStrongBodyRecoilScale) * boost);
        const float trauma = headHit ? serpent.feelStrongHitTrauma : serpent.feelStrongBodyTrauma;
        const int stop = headHit ? serpent.feelStrongHitStopFrames : serpent.feelStrongBodyStopFrames;
        const int stopFrames = std::max(0, static_cast<int>(std::lround(static_cast<float>(stop) * boost)));
        SerpentGround::Impact(world, serpent, std::min(trauma * boost, 1.0f), stopFrames);
        // 止めが明けたあと、少しの間ゆっくり動かす（大蛇がのけぞる所を見せる。止めより優先度が低いので、止めの間は効かない）。
        const float slowShare = headHit ? 1.0f : kBodySlowShare;
        const int slowFrames = static_cast<int>(
            std::lround(static_cast<float>(std::max(serpent.feelStrongSlowFrames, 0)) * slowShare * boost));
        uint64_t slow = 0;
        if (slowFrames > 0)
            slow = Feedback::RequestHitStop(world, kSlowSource, kSlowPriority, stopFrames + slowFrames,
                                            std::clamp(serpent.feelStrongSlowScale, 0.05f, 1.0f));
        GameLog::InfoBounded<128>("Serpent", "ArenaFeel tick=%llu head=%d stop=%d slow=%d accepted=%d",
                                  static_cast<unsigned long long>(tick), static_cast<int>(headHit), stopFrames,
                                  slowFrames, static_cast<int>(slow != 0));
        // 当たった音：爆ぜる音に、頭ならうめきを重ねる。
        const Vec3 heard = headHit ? FaceCenter(serpent) : received.lastAt;
        GameSound::PlayAt(Se::BossFireballMediumImpact, {heard.x, heard.y, heard.z});
        if (headHit)
            GameSound::PlayAt(Se::BossMoan, {heard.x, heard.y, heard.z});
        arena.flinchSeconds = std::max(serpent.feelFlinchSeconds, 0.0f);
        serpent.state.hitFlare = 1.0f;
    } else if (headHit && exposed) {
        SerpentSway::Kick(serpent, shooter);
        SerpentGround::Impact(world, serpent, serpent.feelHeadHitTrauma, 0);
    }
    if (headHit || received.strong) {
        SerpentState& state = serpent.state;
        const Vec3 head = FaceCenter(serpent);
        ++state.hitSerial;
        // 頭への命中は、頭の、撃った側の面。胴への強い弾は、弾が当たった所。
        state.hitAt = headHit ? Add(head, Scale(Normalize(Difference(shooter, head), Scale(state.headForward, -1.0f)),
                                                std::max(serpent.arenaHeadHitRadius, 0.0f) * kHitFaceShare))
                              : received.lastAt;
        state.hitExposed = exposed && headHit;
        state.hitStrong = received.strong;
        state.hitHead = headHit;
    }
    // 逆吸いで吸っている間に頭（口）へ当てると、威力が増え、崩れの数えが多く進む。
    const bool mouth = arena.move == SerpentArenaMove::ReverseInhale && received.headHits > 0;
    // 隙の外の頭：ふだんの弾は arenaGuardDamageScale、強い弾（目覚めた砲撃）は arenaStrongHeadGuardScale（大きい方）。
    const float guard = received.strong ? std::max(serpent.arenaGuardDamageScale, serpent.arenaStrongHeadGuardScale)
                                        : serpent.arenaGuardDamageScale;
    const float headDamage = received.headDamage * (mouth ? std::max(serpent.reverseMouthDamageScale, 1.0f) : 1.0f) *
                             (exposed ? 1.0f : std::clamp(guard, 0.0f, 1.0f));
    float damage = headDamage + received.bodyDamage * std::clamp(serpent.arenaBodyDamageShare, 0.0f, 1.0f);
    // 巻き付く前は、HP を巻き付く割合で止める（その命中で巻き付く）。
    const float coilAt = std::clamp(serpent.coilAtHealth, 0.0f, 0.95f) * arena.maxHealth;
    if (!arena.coilStarted && coilAt > 0.0f && arena.health > coilAt && arena.health - damage <= coilAt) {
        damage = arena.health - coilAt;
        arena.coilPending = true;
    }
    arena.health = std::max(0.0f, arena.health - damage);
    arena.damageTaken += damage;
    arena.hitsHead += received.headHits;
    arena.hitsBody += received.bodyHits;
    if (exposed)
        arena.headHits += received.headHits * (mouth ? 1 + std::max(serpent.reversePostureHits, 0) : 1);
    if (mouth) {
        serpent.ground.reverseMouthHits += received.headHits;
        GameLog::InfoBounded<160>("Serpent", "ArenaMouthHit tick=%llu hits=%d damage=%.1f headHits=%d",
                                  static_cast<unsigned long long>(tick), received.headHits,
                                  static_cast<double>(headDamage), arena.headHits);
    }
    if (arena.health <= 0.0f) {
        Log(serpent, "Hit", tick);
        EnterFlee(serpent, tick);
        return;
    }
    if (arena.coilPending) {
        Log(serpent, "Hit", tick);
        return;
    }
    if (arena.headHits >= std::max(1, serpent.arenaHeadHitsToDown) && arena.move != SerpentArenaMove::Down)
        arena.downPending = true;
    Log(serpent, "Hit", tick);
}

// いまの動きを途中で変えてよいか（外周を回っていて、技を出していない間だけ。崩れ・逃げ・噛みつきは終わるまで続ける）。
bool Interruptible(const Serpent& serpent) {
    return serpent.arena.move == SerpentArenaMove::Circle && !SerpentGround::Busy(serpent);
}

// 噛みつきの後、外周を回る動きへ戻る（回る向きは、いまの進む向きに沿う向き。速さは今のまま続ける）。
void ReturnToCircle(Serpent& serpent, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    const SerpentState& state = serpent.state;
    arena.angle = AngleOf(serpent, state.headPosition);
    const Vec3 counter{-std::sin(arena.angle), 0.0f, std::cos(arena.angle)};
    arena.direction = Dot(state.headForward, counter) >= 0.0f ? 1 : -1;
    SerpentSway::Follow(serpent);
    Enter(serpent, SerpentArenaMove::Circle, tick);
}

// 外周を回る 1 tick。戻り値は、ふだん頭が見る向き（うねりの無い外周の上の、先の点への向き。うねりで首を振らない）。
// 巻き付いた後は、輪の上を地面から coilCircleHeight の高さで回る（低い空を回る。地面には潜らない）。
Vec3 StepCircle(HIKARI::WorldView& world, Serpent& serpent, uint64_t ignore, float dt) {
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const Vec3 head = state.headPosition;
    const bool coiled = arena.coiled;
    const float radius = CircleRadius(serpent);
    const float angle = AngleOf(serpent, head);
    const float ahead = serpent.arenaLookAheadMeters;
    const float carrotAngle = angle + static_cast<float>(arena.direction) * ahead / std::max(radius, 1.0f);
    const float fallback = serpent.arenaDownFallbackHeight;
    Vec3 carrot = RingPoint(serpent, carrotAngle, arena.travelled + ahead, coiled ? 0.0f : serpent.arenaHeight);
    if (coiled)
        carrot.y += ProbeGround(world, carrot.x, carrot.z, head.y, fallback, ignore) + serpent.coilCircleHeight;
    const float height = coiled ? ProbeGround(world, head.x, head.z, head.y, fallback, ignore) + serpent.coilCircleHeight
                                : serpent.arenaHeight;
    const bool far = RingOffset(serpent, head, height) > serpent.arenaReturnDistance;
    const float cruise = coiled ? serpent.coilSpeed : serpent.arenaSpeed;
    const float speed = SerpentSway::CircleSpeed(serpent, far ? serpent.arenaReturnSpeed : cruise, dt);
    SteerAt(serpent, Normalize(Difference(carrot, head), state.headForward), speed, 1.0f, dt);
    arena.travelled += state.speed * dt;
    arena.angle = angle;
    const float lead = 2.0f * ahead;
    const float travelAngle = angle + static_cast<float>(arena.direction) * lead / std::max(radius, 1.0f);
    const Vec3 along{serpent.arenaCenterX + radius * std::cos(travelAngle), height,
                     serpent.arenaCenterZ + radius * std::sin(travelAngle)};
    return far ? state.headForward : Normalize(Difference(along, state.headPosition), state.headForward);
}

// ---- 巻き付き（HP が coilAtHealth を切った命中で入る。無敵。技は出さない）

void StartCoil(Serpent& serpent, Vec3 shooter, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    const Vec3 head = serpent.state.headPosition;
    arena.coilPending = false;
    arena.coilStarted = true;
    arena.downPending = false;
    arena.headHits = 0;
    arena.coilSeconds = 0.0f;
    arena.coilRoared = false;
    const Vec3 outward = Normalize({head.x - serpent.arenaCenterX, 0.0f, head.z - serpent.arenaCenterZ},
                                   Vec3{1.0f, 0.0f, 0.0f});
    arena.coilAway = Normalize(Flat(Difference(head, shooter)), outward);
    SerpentGround::Cancel(serpent);
    Enter(serpent, SerpentArenaMove::CoilRise, tick);
}

void BeginWrap(HIKARI::WorldView& world, Serpent& serpent, uint64_t ignore, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    const SerpentState& state = serpent.state;
    const Vec3 head = state.headPosition;
    arena.coilFrom = head;
    arena.coilAngle = AngleOf(serpent, head);
    const float flat = std::hypot(head.x - serpent.arenaCenterX, head.z - serpent.arenaCenterZ);
    // 降り始めの距離は、頭の真下のまま（輪より内から、外へ広がりながら降りて輪に載る）。輪の距離まで広げてから降りると、
    // 天へ伸びた頭が降り始めに何十 m も横へ飛ぶ。
    arena.coilStartRadius = std::max(flat, serpent.coilWrapStartRadius);
    // 回る角：降りる頭の速さが、いちばん速い半ばで coilWrapSpeed ほどになる角。
    const float seconds = std::max(serpent.coilWrapSeconds, 0.1f);
    const float speed = std::max(serpent.coilWrapSpeed, 1.0f);
    const float radial = (1.0f + 0.5f * kCoilEaseShare) * (arena.coilStartRadius - serpent.coilRadius) / seconds;
    const float drop = std::max(head.y - (serpent.arenaDownFallbackHeight + serpent.coilSlamHeight), 0.0f);
    const float vertical = (1.0f + 0.5f * kCoilDropEaseShare) * drop / seconds;
    const float tangential =
        std::sqrt(std::max(speed * speed - radial * radial - vertical * vertical, 0.09f * speed * speed));
    const float middle = 0.5f * (arena.coilStartRadius + serpent.coilRadius);
    arena.coilSweep = tangential * seconds / std::max(middle, 1.0f);
    // 降り切る所の地面を、ここで 1 度だけ測る（降りながら真下を測り直すと、起伏のたびに頭が上下へ跳ねる）。
    const float end = arena.coilAngle + static_cast<float>(arena.direction) * arena.coilSweep;
    arena.coilFloor = ProbeGround(world, serpent.arenaCenterX + std::cos(end) * serpent.coilRadius,
                                  serpent.arenaCenterZ + std::sin(end) * serpent.coilRadius, serpent.arenaHeight,
                                  serpent.arenaDownFallbackHeight, ignore) +
                      serpent.coilSlamHeight;
    // 倒れ込んだ勢いのまま螺旋へ入る区間。
    const float entry = std::min(kCoilEntrySeconds, 0.6f * seconds);
    const float step = 0.5f / 60.0f;
    const Vec3 toward =
        Scale(Difference(SpiralAt(serpent, entry + step), SpiralAt(serpent, entry - step)), 0.5f / step);
    arena.coilEntry = {head, Scale(state.headForward, state.speed), SpiralAt(serpent, entry), toward, entry};
    Enter(serpent, SerpentArenaMove::CoilWrap, tick);
    GameLog::InfoBounded<200>(
        "Serpent", "ArenaCoilWrap tick=%llu from=(%.2f,%.2f,%.2f) radius=%.1f sweep=%.1f drop=%.1f floor=%.2f",
        static_cast<unsigned long long>(tick), static_cast<double>(head.x), static_cast<double>(head.y),
        static_cast<double>(head.z), static_cast<double>(arena.coilStartRadius),
        static_cast<double>(arena.coilSweep / VectorMath::kRadiansPerDegree), static_cast<double>(drop),
        static_cast<double>(arena.coilFloor));
}

void StepCoilRise(HIKARI::WorldView& world, Serpent& serpent, uint64_t ignore, float dt, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    // 撃った側から少し離れながら、天へまっすぐ。伸び切る手前で、回る向きへ弧を描いて倒れ込む（螺旋へ、折れ曲がらずに入る）。
    const bool crest = arena.moveSeconds > serpent.coilRiseSeconds - kCoilCrestSeconds;
    const Vec3 desired =
        crest ? Normalize(Add(RingTangent(serpent, state.headPosition), {0.0f, -kCoilCrestDown, 0.0f}), kUp)
              : Normalize(Add(Scale(arena.coilAway, 0.3f), kUp), kUp);
    const float speed =
        std::max(std::min(serpent.coilRiseSpeed, state.speed + std::max(serpent.coilRiseAcceleration, 0.0f) * dt),
                 state.speed - kCoilRiseBrake * dt);
    const float turn = kCoilTurnScale * VectorMath::Smoothstep(arena.moveSeconds / kCoilTurnInSeconds);
    SteerAt(serpent, desired, speed, turn, dt);
    if (arena.moveSeconds + kTiny >= serpent.coilRiseSeconds)
        BeginWrap(world, serpent, ignore, tick);
}

// 頭の下の地面から、大きな土煙と土くれを上げる（scale は大きさ。1 が叩きつけた瞬間）。
void CoilDust(Serpent& serpent, float scale) {
    const SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    state.coilDustAt = {state.headPosition.x, arena.coilFloor - serpent.coilSlamHeight, state.headPosition.z};
    state.coilDustScale = scale;
    ++state.coilDustSerial;
}

void BeginSlam(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    const SerpentState& state = serpent.state;
    const Vec3 head = state.headPosition;
    arena.coiled = true;
    arena.wallRise = 0.0f;
    arena.travelled = 0.0f;
    // 壁の雷は、叩きつけと咆哮が終わって戦いに戻ってから最短の間を置いて落とし始める。
    serpent.ground.wallBoltClock = std::max(serpent.coilWallBoltMinSeconds, 0.5f);
    SerpentGround::Impact(world, serpent, serpent.coilSlamTrauma, serpent.coilSlamStopFrames);
    const Vec3 center{serpent.arenaCenterX, head.y, serpent.arenaCenterZ};
    // 輪を壁にする時：輪の外（と壁の中）にいるプレイヤーは、叩きつけの気流で内へ押し込む。
    float pushed = 0.0f;
    if (view.player != nullptr && serpent.coilWallEnabled) {
        const Vec3 out = Flat(Difference(view.center, center));
        const float flat = Length(out);
        const float limit = serpent.coilRadius - serpent.coilWallPad - std::max(serpent.coilSlamPushInside, 0.0f);
        if (flat > limit && flat > kTiny) {
            pushed = flat - limit;
            const int frames = std::clamp(static_cast<int>(pushed / kSlamPushSpeed * 60.0f), kSlamPushMinFrames,
                                          kSlamPushMaxFrames);
            PlayerRules::AddRecoil(*view.player, Scale(out, -1.0f / flat), pushed, frames, 2.0f);
        }
    }
    // 落ちてきた勢いのまま、輪に沿って地を滑り始める。
    const Vec3 velocity = Scale(state.headForward, state.speed);
    arena.coilSlideSpeed = std::max(Dot(velocity, RingTangent(serpent, head)), 0.0f);
    arena.coilSlideFall = velocity.y;
    arena.coilReared = false;
    arena.coilRoared = false;
    // 叩きつけた所：大きな土煙、地を這って広がる体の煙、衝撃のゆがみ、重い落下の音。
    CoilDust(serpent, kCoilSlamDustScale);
    ++serpent.state.slamSerial;
    serpent.state.slamScale = 1.0f;
    serpent.state.slamAt = serpent.state.coilDustAt;
    ++serpent.state.blastSerial;
    serpent.state.blastAt = serpent.state.coilDustAt;
    GameSound::PlayAt(Se::BossHeavyBodyfall, {head.x, head.y, head.z});
    // 吠える所の見当（首をもたげ始める時に、滑り終えた所から決め直す）：滑る先の、内へ coilRoarInside、地面から
    // coilRoarHeight。演出のカメラが、叩きつけの時に構図を決めるのに使う。
    const Vec3 inward = Normalize(Flat(Difference(center, head)), Vec3{1.0f, 0.0f, 0.0f});
    const float slide = 0.5f * (arena.coilSlideSpeed + kCoilSlideSpeed) * kCoilSlideSeconds + kCoilRearAhead;
    arena.coilRoarAt =
        Add(Add(head, Scale(RingTangent(serpent, head), slide)), Scale(inward, std::max(serpent.coilRoarInside, 0.0f)));
    arena.coilRoarAt.y = arena.coilFloor - serpent.coilSlamHeight + serpent.coilRoarHeight;
    Enter(serpent, SerpentArenaMove::CoilSlam, tick);
    GameLog::InfoBounded<200>(
        "Serpent", "ArenaCoilSlam tick=%llu head=(%.2f,%.2f,%.2f) pushed=%.2f roar=(%.2f,%.2f,%.2f)",
        static_cast<unsigned long long>(tick), static_cast<double>(head.x), static_cast<double>(head.y),
        static_cast<double>(head.z), static_cast<double>(pushed), static_cast<double>(arena.coilRoarAt.x),
        static_cast<double>(arena.coilRoarAt.y), static_cast<double>(arena.coilRoarAt.z));
}

void StepCoilWrap(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt,
                  uint64_t tick) {
    const SerpentArenaRuntime& arena = serpent.arena;
    const float t = arena.moveSeconds;
    HeadTo(serpent, t < arena.coilEntry.seconds ? GlideAt(arena.coilEntry, t) : SpiralAt(serpent, t), dt);
    if (t + kTiny >= std::max(serpent.coilWrapSeconds, 0.1f))
        BeginSlam(world, serpent, view, tick);
}

// 叩きつけた勢いで、輪に沿って地を滑る 1 tick：速さを落としながら、地面の起伏をならして頭を地に載せる（地の下へ潜らない）。
void StepCoilSlide(HIKARI::WorldView& world, Serpent& serpent, uint64_t ignore, float dt) {
    SerpentArenaRuntime& arena = serpent.arena;
    const Vec3 head = serpent.state.headPosition;
    arena.coilSlideSpeed = VectorMath::Approach(arena.coilSlideSpeed, kCoilSlideSpeed, kCoilSlideSpeedSeconds, dt);
    Vec3 next = Add(head, Scale(RingTangent(serpent, head), arena.coilSlideSpeed * dt));
    const float ground =
        ProbeGround(world, next.x, next.z, serpent.arenaHeight, serpent.arenaDownFallbackHeight, ignore);
    arena.coilFloor =
        VectorMath::Approach(arena.coilFloor, ground + serpent.coilSlamHeight, kCoilSlideGroundSeconds, dt);
    next.y = VectorMath::Approach(head.y + arena.coilSlideFall * dt, arena.coilFloor - kCoilSlideSink,
                                  kCoilSlideHeightSeconds, dt);
    arena.coilSlideFall = VectorMath::Approach(arena.coilSlideFall, 0.0f, kCoilSlideFallSeconds, dt);
    HeadTo(serpent, next, dt);
}

// 首をもたげ始める：滑り終えた勢いのまま、滑る向きの先の輪の内の高い所（吠える所）へ上がる。
void BeginCoilRear(HIKARI::WorldView& world, Serpent& serpent, uint64_t ignore) {
    SerpentArenaRuntime& arena = serpent.arena;
    const SerpentState& state = serpent.state;
    const Vec3 head = state.headPosition;
    const Vec3 inward =
        Normalize({serpent.arenaCenterX - head.x, 0.0f, serpent.arenaCenterZ - head.z}, Vec3{1.0f, 0.0f, 0.0f});
    Vec3 roar = Add(Add(head, Scale(RingTangent(serpent, head), kCoilRearAhead)),
                    Scale(inward, std::max(serpent.coilRoarInside, 0.0f)));
    roar.y = ProbeGround(world, roar.x, roar.z, serpent.arenaHeight, serpent.arenaDownFallbackHeight, ignore) +
             serpent.coilRoarHeight;
    arena.coilRear = {head, Scale(state.headForward, state.speed), roar, Vec3{}, kCoilRearSeconds};
    arena.coilRoarAt = roar;
    arena.coilReared = true;
    // 頭のすぐ後ろを首にして（胸は輪の上に残る）、首の姿勢で持ち上げる。頭の通った跡を胴がそのままたどると、輪から頭まで
    // 角のある棒になり、首が胴とつながって見えない。体が短くて構えられない時は、ふつうに動かす。
    (void)SerpentMotion::BeginNeck(serpent, kCoilNeckMeters);
}

// 叩きつけ：勢いで輪に沿って滑り、そのまま首をもたげてプレイヤーへ向き直り、頭を反らして吠えてから輪を回り始める。
void StepCoilSlam(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick,
                  Vec3& travel, bool& watch) {
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const float t = arena.moveSeconds;
    watch = false;
    if (t < kCoilSlideSeconds) {
        StepCoilSlide(world, serpent, view.object.value, dt);
        if (std::floor(t / kCoilSlideDustSeconds) > std::floor((t - dt) / kCoilSlideDustSeconds) && t > dt)
            CoilDust(serpent, kCoilSlideDustScale);
        travel = state.headForward;
    } else {
        if (!arena.coilReared)
            BeginCoilRear(world, serpent, view.object.value);
        // 区間は、前の tick の所から始まる（この tick にも 1 歩進む）。
        const float rear = t - kCoilSlideSeconds + dt;
        const float roaring = t - serpent.coilRoarAt;
        const Vec3 base = GlideAt(arena.coilRear, rear);
        // プレイヤーの方へ向き直りながら頭を反らして吠え、吠え終えてから見下ろす。
        const Vec3 toPlayer =
            view.player != nullptr ? Normalize(Difference(view.center, base), state.headForward) : state.headForward;
        const Vec3 skyward =
            Normalize(Add(Normalize(Flat(toPlayer), state.headForward), Scale(kUp, kCoilRoarSkyward)), kUp);
        const Vec3 look = roaring > kCoilRoarHoldSeconds ? toPlayer : skyward;
        // 吠える瞬間に頭を突き出し、少し引いて収まる。
        const float thrust = VectorMath::Smoothstep(roaring / kCoilRoarThrustSeconds) *
                             (1.0f - kCoilRoarSettle * VectorMath::Smoothstep((roaring - kCoilRoarThrustSeconds) /
                                                                              kCoilRoarSettleSeconds));
        // 吠えた後は、体ごとゆっくり揺れて、生きて構えている（止まった像に見せない）。
        const float swaying = std::max(roaring - kCoilRoarThrustSeconds, 0.0f);
        const float sway = VectorMath::Smoothstep(swaying / kCoilSwayInSeconds);
        const float phase = VectorMath::kTau * swaying / kCoilSwaySeconds;
        const Vec3 side = Normalize({-toPlayer.z, 0.0f, toPlayer.x}, Vec3{1.0f, 0.0f, 0.0f});
        const Vec3 at = Add(Add(base, Scale(skyward, kCoilRoarThrust * thrust)),
                            Add(Scale(side, kCoilSwaySide * sway * std::sin(phase)),
                                Vec3{0.0f, kCoilSwayUp * sway * std::sin(2.0f * phase), 0.0f}));
        // 頭は、決めた速さの上限で向きを変える（1 tick で向きを替えると、頭が跳んで見える）。
        const float turn = kCoilRearTurnDegrees * VectorMath::kRadiansPerDegree *
                           VectorMath::Smoothstep(rear / kCoilRearTurnInSeconds) * dt;
        travel = VectorMath::TurnAtMost(state.headForward, look, turn, kTiny);
        const float raised = VectorMath::Smoothstep(rear / kCoilNeckSeconds);
        SerpentMotion::PoseHead(serpent, at, travel, kCoilNeckLift * raised, 0.0f, dt);
    }
    if (!arena.coilRoared && t + kTiny >= serpent.coilRoarAt) {
        arena.coilRoared = true;
        state.roarSeconds = 0.0f;
        GameSound::PlayAt(Se::BossRoar, {state.headPosition.x, state.headPosition.y, state.headPosition.z});
        SerpentGround::Impact(world, serpent, 0.5f * serpent.coilSlamTrauma, 0);
        Log(serpent, "CoilRoar", tick);
    }
    if (t + kTiny < serpent.coilSlamSeconds)
        return;
    SerpentGround::Finish(serpent, serpent.groundFirstSeconds, false);
    // 回る向きは、巻いた向きのまま（頭はプレイヤーを向いていて、いまの向きから決めると逆へ折り返すことがある）。
    const int direction = arena.direction;
    ReturnToCircle(serpent, tick);
    arena.direction = direction;
}

// 入りの演出の終わりに、見据えて構える 1 tick：決めた所へ頭を運び、着いた後はゆっくり揺れながら、プレイヤーを見続ける。
void StepStare(Serpent& serpent, const SerpentPlayerView& view, float dt, Vec3& travel, bool& watch) {
    SerpentArenaRuntime& arena = serpent.arena;
    const SerpentState& state = serpent.state;
    const float t = arena.moveSeconds;
    const Vec3 base = GlideAt(arena.stareGlide, t);
    const Vec3 toPlayer =
        view.player != nullptr ? Normalize(Difference(view.center, base), state.headForward) : state.headForward;
    const Vec3 look =
        arena.stareSkyward > kTiny
            ? Normalize(Add(Normalize(Flat(toPlayer), state.headForward), Scale(kUp, arena.stareSkyward)), kUp)
            : toPlayer;
    const Vec3 side = Normalize({-toPlayer.z, 0.0f, toPlayer.x}, Vec3{1.0f, 0.0f, 0.0f});
    const float settled = std::max(t - arena.stareGlide.seconds, 0.0f);
    const float sway = VectorMath::Smoothstep(settled / kCoilSwayInSeconds);
    const float phase = VectorMath::kTau * settled / kCoilSwaySeconds;
    const Vec3 at = Add(base, Add(Scale(side, kCoilSwaySide * sway * std::sin(phase)),
                                  Vec3{0.0f, kCoilSwayUp * sway * std::sin(2.0f * phase), 0.0f}));
    const float turn =
        kCoilRearTurnDegrees * VectorMath::kRadiansPerDegree * VectorMath::Smoothstep(t / kCoilRearTurnInSeconds) * dt;
    travel = VectorMath::TurnAtMost(state.headForward, look, turn, kTiny);
    watch = false;
    SerpentMotion::PoseHead(serpent, at, travel, kCoilNeckLift, 0.0f, dt);
}

void StepDown(HIKARI::WorldView& world, Serpent& serpent, Vec3 player, bool hasPlayer, float dt, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const Vec3 to = Difference(arena.downAt, state.headPosition);
    const float distance = Length(to);
    if (distance > kDownArriveMeters) {
        Steer(serpent, Scale(to, 1.0f / distance), std::min(serpent.arenaDownSpeed, distance * kDownBrakeRate),
              kRushTurnScale, dt);
    } else {
        SerpentMotion::SetHead(serpent, state.headPosition, {0.0f, 0.0f, 0.0f}, dt);
        // 頭が地面に落ちた：そばにいれば揺れとヒットストップ。
        if (!arena.downLanded) {
            arena.downLanded = true;
            const float near =
                hasPlayer ? 1.0f - VectorMath::Clamp01(Length(Difference(player, state.headPosition)) /
                                                       std::max(serpent.feelDownMeters, 1.0f))
                          : 0.0f;
            if (near > 0.0f)
                SerpentGround::Impact(world, serpent, serpent.feelDownTrauma * near, serpent.feelDownStopFrames);
            GameSound::PlayAt(Se::BossHeavyBodyfall,
                              {state.headPosition.x, state.headPosition.y, state.headPosition.z});
            Log(serpent, "DownLanded", tick);
        }
    }
    if (arena.moveSeconds >= serpent.arenaDownSeconds) {
        SerpentGround::Finish(serpent, serpent.groundAfterDownSeconds, false);
        ReturnToCircle(serpent, tick);
    }
}

void StepFlee(Serpent& serpent, float dt) {
    SerpentState& state = serpent.state;
    const Vec3 head = state.headPosition;
    const Vec3 flatForward = Normalize({state.headForward.x, 0.0f, state.headForward.z}, {0.0f, 0.0f, 1.0f});
    const Vec3 out = Normalize({head.x - serpent.arenaCenterX, 0.0f, head.z - serpent.arenaCenterZ}, flatForward);
    const Vec3 desired = Normalize(Add(out, {0.0f, std::max(0.0f, serpent.arenaFleeClimb), 0.0f}), {0.0f, 1.0f, 0.0f});
    Steer(serpent, desired, serpent.arenaFleeSpeed, kRushTurnScale, dt);
}

// 弾の当たりの球：見えている頭と、首の付け根から後ろ arenaBodyHitLength m までの胴。逃げている間は出さない。
void PublishTargets(HIKARI::ObjectView object, const Serpent& serpent, uint64_t tick) {
    const uint64_t owner = object.GetHandle().value;
    const SerpentState& state = serpent.state;
    if (serpent.arena.move == SerpentArenaMove::Flee) {
        ShotTargets::Withdraw(owner);
        return;
    }
    std::array<ShotTargets::Sphere, ShotTargets::kSphereCapacity> spheres{};
    size_t count = 0;
    spheres[count++] = {FaceCenter(serpent), std::max(0.0f, serpent.arenaHeadHitRadius), ShotTargets::Part::Head};
    const float radius = state.bodyRadius * std::max(0.0f, serpent.arenaBodyHitScale);
    if (radius > kTiny) {
        // 首の付け根（頭の当たりの球のすぐ後ろ）から、胴の球を並べる。
        spheres[count++] = {state.headPosition, radius, ShotTargets::Part::Body};
        const float spacing = std::max(radius * kBodySphereSpacingShare, 0.5f);
        float arc = 0.0f;
        float next = spacing;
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

// 大蛇の物体を、見えている頭の真ん中へ置く（ロックオンのカメラと照準は、物体の位置を見る）。
void PlaceObject(HIKARI::ObjectView object, const Serpent& serpent) {
    HIKARI::GameProjectTransform transform{};
    if (!object.GetWorldTransform(transform))
        return;
    transform.position = FaceCenter(serpent);
    (void)object.SetWorldTransform(transform);
}

void Trace(const Serpent& serpent, uint64_t tick) {
    if (!TraceInterval::Due(serpent.traceEveryFrames, tick))
        return;
    const Vec3 head = serpent.state.headPosition;
    GameLog::InfoBounded<320>(
        "Serpent",
        "ArenaTrace tick=%llu move=%s moveSeconds=%.2f head=(%.2f,%.2f,%.2f) speed=%.2f ring=%.2f "
        "angle=%.3f length=%.1f health=%.1f headHits=%d coiled=%d wall=%.2f",
        static_cast<unsigned long long>(tick), MoveName(serpent.arena.move),
        static_cast<double>(serpent.arena.moveSeconds), static_cast<double>(head.x), static_cast<double>(head.y),
        static_cast<double>(head.z), static_cast<double>(serpent.state.speed),
        static_cast<double>(RingOffset(serpent, head, serpent.arena.coiled ? head.y : serpent.arenaHeight)),
        static_cast<double>(serpent.arena.angle), static_cast<double>(serpent.state.bodyLength),
        static_cast<double>(serpent.arena.health), serpent.arena.headHits, static_cast<int>(serpent.arena.coiled),
        static_cast<double>(serpent.arena.wallRise));
}

} // namespace

void Steer(Serpent& serpent, Vec3 desired, float targetSpeed, float turnScale, float dt) {
    const float change = std::max(0.0f, serpent.arenaAcceleration) * dt;
    const float now = serpent.state.speed;
    SteerAt(serpent, desired, std::max(0.0f, now + std::clamp(targetSpeed - now, -change, change)), turnScale, dt);
}

void Begin(Serpent& serpent) {
    SerpentAttacks::Reset(serpent);
    SerpentSway::Begin(serpent);
    SerpentGround::Begin(serpent);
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
    serpent.state.wallGroundKnown = false;
    serpent.state.coiling = false;
    serpent.state.coiled = false;
    serpent.state.health = 1.0f;
    serpent.state.exposed = 0.0f;
    serpent.state.fire = kFireIdle;
    serpent.state.windup = 0.0f;
    serpent.state.rush = 0.0f;
    // 確かめ用：後半（巻き付いた後）から始める。
    if (serpent.testCoiled) {
        arena.coilStarted = true;
        arena.coiled = true;
        arena.wallRise = 1.0f;
        arena.coilSeconds = 1000.0f;
        if (serpent.coilAtHealth > 0.0f)
            arena.health = std::min(arena.health, std::clamp(serpent.coilAtHealth, 0.0f, 0.95f) * arena.maxHealth);
    }
}

void Step(HIKARI::WorldView& world, HIKARI::ObjectView object, Serpent& serpent, const SerpentPlayerView& view,
          float dt, uint64_t tick) {
    SerpentArenaRuntime& arena = serpent.arena;
    // 強い弾を受けた後：体の火の燃え上がりを引かせ、ひるみの間は、大蛇の時間を遅くする（始めがいちばん遅く、だんだん戻る）。
    serpent.state.hitFlare = std::max(0.0f, serpent.state.hitFlare - dt / std::max(serpent.feelFlareSeconds, 0.05f));
    if (arena.flinchSeconds > 0.0f) {
        const float left = VectorMath::Clamp01(arena.flinchSeconds / std::max(serpent.feelFlinchSeconds, 0.05f));
        arena.flinchSeconds = std::max(0.0f, arena.flinchSeconds - dt);
        dt *= VectorMath::Lerp(1.0f, std::clamp(serpent.feelFlinchSlow, 0.05f, 1.0f), VectorMath::Smoothstep(left));
    }
    arena.moveSeconds += dt;
    // 乗っていない筋斗雲の流体の域を休ませる（島の上の戦いの間は乗らない）。
    if (serpent.arenaParkCloud && view.mount != nullptr && !view.riding)
        view.mount->parkTicks = 2;
    // 体の長さ：演出の長さから戦いの長さへ、showShrinkSeconds で寄せる。巻き付いたら、巻き付く間に輪の長さへ伸ばす。
    const float shrink =
        serpent.showShrinkSeconds > 0.0f ? VectorMath::Clamp01(serpent.modeSeconds / serpent.showShrinkSeconds) : 1.0f;
    float lengthCap = VectorMath::Lerp(serpent.shrinkFrom, serpent.arenaLength, shrink);
    if (arena.coilStarted) {
        arena.coilSeconds += dt;
        const float grow = VectorMath::Clamp01(
            arena.coilSeconds / std::max(serpent.coilRiseSeconds + serpent.coilWrapSeconds, 0.1f));
        lengthCap = VectorMath::Lerp(lengthCap, serpent.coilLength, VectorMath::Smoothstep(grow));
    }
    serpent.lengthCap = lengthCap;
    if (arena.coiled && serpent.coilWallEnabled)
        arena.wallRise = VectorMath::Clamp01(arena.wallRise + dt / std::max(serpent.coilWallRiseSeconds, 0.05f));
    else
        arena.wallRise = 0.0f;
    const bool hasPlayer = view.player != nullptr;
    const Vec3 shooter = hasPlayer ? view.center
                                   : Difference(serpent.state.headPosition, Scale(serpent.state.headForward, 10.0f));
    TakeHits(world, serpent, object, shooter, dt, tick);
    if (arena.coilPending && arena.move != SerpentArenaMove::Flee)
        StartCoil(serpent, shooter, tick);
    if (arena.downPending && Interruptible(serpent))
        EnterDown(world, serpent, tick, serpent.arenaDownInward);
    // 技（落雷・煙弾を進め、外周を回っていれば次の技を選ぶ。噛みつき・ブレス・突進は動きを変える）。
    const SerpentArenaMove begin = SerpentGround::Step(world, serpent, view, dt, tick);
    if (begin != SerpentArenaMove::Circle)
        Enter(serpent, begin, tick);
    Vec3 travel = serpent.state.headForward;
    bool biting = false;
    bool biteWatch = false;
    switch (arena.move) {
    case SerpentArenaMove::Circle: travel = StepCircle(world, serpent, view.object.value, dt); break;
    case SerpentArenaMove::Down: StepDown(world, serpent, view.center, hasPlayer, dt, tick); break;
    case SerpentArenaMove::Flee: StepFlee(serpent, dt); break;
    case SerpentArenaMove::CoilRise: StepCoilRise(world, serpent, view.object.value, dt, tick); break;
    case SerpentArenaMove::CoilWrap: StepCoilWrap(world, serpent, view, dt, tick); break;
    case SerpentArenaMove::Stare:
        biting = true;
        StepStare(serpent, view, dt, travel, biteWatch);
        break;
    case SerpentArenaMove::CoilSlam:
        biting = true;
        StepCoilSlam(world, serpent, view, dt, tick, travel, biteWatch);
        break;
    default: {
        biting = true;
        switch (SerpentGround::StepMove(world, serpent, view, dt, tick, travel, biteWatch)) {
        case SerpentGround::MoveResult::Continue: break;
        case SerpentGround::MoveResult::Done:
            SerpentGround::Finish(serpent, serpent.groundIntervalSeconds, true);
            ReturnToCircle(serpent, tick);
            biting = false;
            break;
        case SerpentGround::MoveResult::DownHere:
            SerpentGround::Finish(serpent, serpent.groundAfterDownSeconds, false);
            EnterDown(world, serpent, tick, 0.0f);
            biting = false;
            break;
        }
        break;
    }
    }
    if (arena.move != SerpentArenaMove::Circle) {
        SerpentSway::Follow(serpent);
        if (!biting)
            travel = serpent.state.headForward;
    }
    // 見た目へ渡す輪の壁。
    SerpentState& state = serpent.state;
    state.wallRise = arena.coiled ? arena.wallRise : 0.0f;
    state.wallRadius = serpent.coilRadius;
    state.wallCenter = {serpent.arenaCenterX, serpent.arenaDownFallbackHeight, serpent.arenaCenterZ};
    state.coiling = Coiling(arena.move);
    state.coilLanding =
        arena.move == SerpentArenaMove::CoilWrap && arena.moveSeconds >= serpent.coilWrapSeconds - kCoilLandingSeconds;
    state.presenting = state.coiling || arena.move == SerpentArenaMove::Stare;
    state.coiled = arena.coiled;
    state.health = arena.maxHealth > 0.0f ? std::clamp(arena.health / arena.maxHealth, 0.0f, 1.0f) : 1.0f;
    state.fire = VectorMath::Approach(state.fire, FireTarget(serpent), kFireSeconds, dt);
    // 強い弾を受けた直後は、頭の火も燃え上がる。
    state.fire = std::max(state.fire, std::min(1.0f, FireTarget(serpent) + kHitFlareFire * state.hitFlare));
    // 予備の間（噛みつき・突進の構え、咆哮で寄って向き直る間）：頭の火を、ふだんの上限より強く燃え上がらせる。
    const bool winding = arena.move == SerpentArenaMove::BiteCoil || arena.move == SerpentArenaMove::DashCoil ||
                         (arena.move == SerpentArenaMove::RoarFace && !serpent.ground.roared);
    state.windup =
        VectorMath::Clamp01(state.windup + (winding ? dt / kWindupInSeconds : -dt / kWindupOutSeconds));
    // 突きの勢い：飛びかかる間と、突進で地面すれすれをプレイヤーへ突き進む間（頭が通り過ぎたら引く。通り過ぎた後も画が
    // 流れ続けると、はねられた・よけた瞬間がぼやける）。
    const bool rushing =
        arena.move == SerpentArenaMove::BiteLunge ||
        (arena.move == SerpentArenaMove::DashCross && !serpent.ground.dashOut && !serpent.ground.dashPassed);
    state.rush = VectorMath::Clamp01(state.rush + (rushing ? dt / kRushInSeconds : -dt / kRushOutSeconds));
    state.headFocus = serpent.neck.active || arena.move == SerpentArenaMove::BiteApproach ||
                      arena.move == SerpentArenaMove::ReverseMove || arena.move == SerpentArenaMove::ReverseOpen ||
                      arena.move == SerpentArenaMove::ReverseInhale || arena.move == SerpentArenaMove::ReverseRecover;
    state.exposed = VectorMath::Clamp01(state.exposed +
                                        (Exposed(arena.move) ? dt / kExposeInSeconds : -dt / kExposeOutSeconds));
    // 輪の下の地面の高さ：巻き付いた最初の tick に 1 度だけ測る（見た目が、地の割れ目から煙を出す高さ）。
    if (arena.coiled && !state.wallGroundKnown) {
        for (size_t k = 0; k < kSerpentWallSamples; ++k) {
            const float angle = VectorMath::kTau * static_cast<float>(k) / static_cast<float>(kSerpentWallSamples);
            const float x = serpent.arenaCenterX + std::cos(angle) * serpent.coilRadius;
            const float z = serpent.arenaCenterZ + std::sin(angle) * serpent.coilRadius;
            state.wallGround[k] = ProbeGround(world, x, z, serpent.arenaHeight, serpent.arenaDownFallbackHeight,
                                              view.object.value);
        }
        state.wallGroundKnown = true;
    }
    // 体の動き（波・のけぞり・見る向き・傾き）。当たりの球は、波を重ねた背骨に置く。
    bool watch = biting ? biteWatch
                        : hasPlayer && arena.move != SerpentArenaMove::Flee && !Coiling(arena.move) &&
                              Length(Difference(view.center, serpent.state.headPosition)) <= serpent.swayWatchRange;
    Vec3 lookAt = view.center;
    // 落雷を呼ぶ間は、プレイヤーを見ずに空を仰ぐ（進む向きの先の空を見る。傾きは進む向きのまま）。
    if (arena.move == SerpentArenaMove::Circle && SerpentGround::Calling(serpent)) {
        watch = true;
        lookAt = Add(serpent.state.headPosition,
                     Scale(Normalize(Add(Normalize(travel, serpent.state.headForward), Vec3{0.0f, kCallSkyTilt, 0.0f}), kUp),
                           100.0f));
    }
    SerpentSway::Apply(serpent, travel, watch, lookAt, dt);
    SerpentGround::StepContact(serpent, view, dt, tick);
    state.tremor = VectorMath::Approach(state.tremor, serpent.ground.tremor, kTremorSeconds, dt);
    PublishTargets(object, serpent, tick);
    PlaceObject(object, serpent);
    Trace(serpent, tick);
    SerpentSway::Trace(serpent, tick);
}

void Stare(Serpent& serpent, Vec3 to, float seconds, float skyward, uint64_t tick) {
    if (serpent.state.mode != SerpentMode::Arena || serpent.arena.move == SerpentArenaMove::Flee)
        return;
    SerpentArenaRuntime& arena = serpent.arena;
    const SerpentState& state = serpent.state;
    const bool posing = arena.move == SerpentArenaMove::Stare;
    // 構えて止まっている所からは、速さ 0 から運ぶ（首の姿勢の間、頭の向きは進む向きではない）。
    const Vec3 velocity = posing ? Vec3{} : Scale(Normalize(state.headForward, kUp), state.speed);
    arena.stareGlide = {state.headPosition, velocity, to, Vec3{}, std::max(seconds, 0.1f)};
    arena.stareSkyward = std::max(skyward, 0.0f);
    if (!posing)
        (void)SerpentMotion::BeginNeck(serpent, kCoilNeckMeters);
    Enter(serpent, SerpentArenaMove::Stare, tick);
}

void EndStare(Serpent& serpent, uint64_t tick) {
    if (serpent.state.mode != SerpentMode::Arena || serpent.arena.move != SerpentArenaMove::Stare)
        return;
    const int direction = serpent.arena.direction;
    ReturnToCircle(serpent, tick);
    serpent.arena.direction = direction;
}

void Leave(HIKARI::ObjectView object) { ShotTargets::Withdraw(object.GetHandle().value); }

Vec3 FaceCenter(const Serpent& serpent) {
    const SerpentState& state = serpent.state;
    return Add(state.headPosition, Scale(Normalize(FaceForward(state), state.headForward),
                                         std::max(serpent.arenaFaceMeters, 0.0f)));
}

Vec3 CoilLanding(const Serpent& serpent) { return SpiralAt(serpent, serpent.coilWrapSeconds); }

Vec3 Snout(const Serpent& serpent) {
    const SerpentState& state = serpent.state;
    return Add(state.headPosition, Scale(Normalize(FaceForward(state), state.headForward),
                                         std::max(serpent.arenaSnoutMeters, 0.0f)));
}

bool Defeated(const Serpent& serpent) {
    return serpent.state.mode == SerpentMode::Arena && serpent.arena.move == SerpentArenaMove::Flee;
}

void Empty(Serpent& serpent, uint64_t tick) {
    if (serpent.state.mode != SerpentMode::Arena || serpent.arena.move == SerpentArenaMove::Flee)
        return;
    Log(serpent, "Empty", tick);
    EnterFlee(serpent, tick);
}

bool Coiling(SerpentArenaMove move) {
    return move == SerpentArenaMove::CoilRise || move == SerpentArenaMove::CoilWrap ||
           move == SerpentArenaMove::CoilSlam;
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
    case SerpentArenaMove::BiteApproach: return "BiteApproach";
    case SerpentArenaMove::BiteCoil: return "BiteCoil";
    case SerpentArenaMove::BiteLunge: return "BiteLunge";
    case SerpentArenaMove::BiteStuck: return "BiteStuck";
    case SerpentArenaMove::BiteSlide: return "BiteSlide";
    case SerpentArenaMove::BreathMove: return "BreathMove";
    case SerpentArenaMove::BreathRear: return "BreathRear";
    case SerpentArenaMove::BreathSweep: return "BreathSweep";
    case SerpentArenaMove::BreathRecover: return "BreathRecover";
    case SerpentArenaMove::DashCoil: return "DashCoil";
    case SerpentArenaMove::DashCross: return "DashCross";
    case SerpentArenaMove::CoilRise: return "CoilRise";
    case SerpentArenaMove::CoilWrap: return "CoilWrap";
    case SerpentArenaMove::CoilSlam: return "CoilSlam";
    case SerpentArenaMove::ReverseMove: return "ReverseMove";
    case SerpentArenaMove::ReverseOpen: return "ReverseOpen";
    case SerpentArenaMove::ReverseInhale: return "ReverseInhale";
    case SerpentArenaMove::ReverseRecover: return "ReverseRecover";
    case SerpentArenaMove::RoarFace: return "RoarFace";
    case SerpentArenaMove::Stare: return "Stare";
    }
    return "Unknown";
}

} // namespace Project_TD2_2::SerpentArena
