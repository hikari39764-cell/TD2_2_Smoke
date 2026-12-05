#include "BossSmoke.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/FluidView.h"
#include "../Common/FireObstacle.h"
#include "../Common/FluidChannels.h"
#include "../Common/FluidEmit.h"
#include "../Common/FluidSubmit.h"
#include "BossMath.h"
#include "BossPose.h"

namespace Project_TD2_2 {
namespace {

using namespace BossMath;

// 1 フレームにボスが出す注入の上限。場の霧の域が受け取れる干渉は 32 個までで、プレイヤー・ヒョウタン側の枠を残す。
constexpr uint32_t kEmitBudget = 20;
// 流体への提出 ID（持ち主はボスの物体なので、ヒョウタンの ID とは重ならない）。
constexpr uint64_t kSwordOuterId = 1, kSwordInnerId = 2, kKamaeId = 3, kBodyId = 4, kDepositBase = 10, kWaveBase = 32;
// 残り煙の枠（爆発の跡の煙も含む）の ID は kDepositBase から枠の数だけ。斬撃の ID と重ねない。
static_assert(kDepositBase + kBossDepositCapacity <= kWaveBase);
// 爆発が足元の霧を押す力の提出 ID と、押す向きの数、地面からの高さ (m)。
// 霧が持ち上がってカメラを覆わないよう、押す向きを地面と平行にする。
constexpr uint64_t kBlastPushBase = 110;
constexpr uint64_t kFireObstacleId = 5;
constexpr int kBlastPushCount = 6;
constexpr float kBlastPushHeight = 0.3f;
// 回し蹴りの霞の輪が足元の霧を外へ押す力の提出 ID と、輪に並べる向きの数（爆発と同じ、向きのある押しを輪に並べる）。
constexpr uint64_t kRingPushBase = 160;
// 飛ぶ斬撃が、真下の場の霧を左右へ割る押しの提出 ID（斬撃 1 つにつき左右 2 つ）。
constexpr uint64_t kWavePartBase = 200;
// 貫通の型で駆ける体が、足元の場の霧を左右へ割る押しの提出 ID（左右 2 つ）。斬撃の割りの枠の後ろ。
constexpr uint64_t kPiercePartBase = 230;
static_assert(kWavePartBase + kBossWaveCapacity * 2 <= kPiercePartBase);
// 振りで場の霧を揺らす力（刀の外側・内側の 2 つ）。
constexpr uint64_t kSwingPushBase = 300;
// 両手の霧の刀：刀身に沿って霧を入れる点の数と、その提出 ID。
constexpr uint64_t kTwoHandMistPoints = 4;
constexpr uint64_t kTwoHandMistBase = 310;
// 左手にまとう霧の提出 ID と、吹き出す向きが左手の周りを 1 秒に回る回数。
constexpr uint64_t kLeftHandMistId = 320;
constexpr float kLeftHandMistTurnsPerSecond = 1.5f;
// 範囲爆発の溜め：足元の霧と場の火を、左手の真下へ寄せる力の提出 ID と、輪に並べる数。
constexpr uint64_t kGatherPullBase = 330;
constexpr int kGatherPullCount = 6;
// …掌へ渦を巻いて流れ込む腕（手の域へ入れる細い注入）の提出 ID と本数の上限、掌のそばで終わる距離 (m)、
// 掌へ近づく速さの曲がり（1 より小さいと、掌の近くほど速い＝吸い込まれる）、立ちのぼり始める高さ（地面から m）。
constexpr uint64_t kGatherArmBase = 340;
constexpr int kGatherArmMax = 8;
constexpr float kGatherArmInner = 0.35f;
constexpr float kGatherArmCurve = 0.6f;
constexpr float kGatherArmFloor = 0.15f;
// …立ちのぼり始めを薄く入れる区間（1 周のうちの割合）と、腕ごとの濃さのばらつき（0〜1。その分だけ薄い腕が混ざる）。
constexpr float kGatherArmFadeIn = 0.12f;
constexpr float kGatherArmVary = 0.35f;
// 回転連撃の渦：足元の場の霧と場の火を、ボスの周りの輪の接線へ回す力の提出 ID と、輪に並べる数。
constexpr uint64_t kSpinVortexBase = 350;
constexpr int kSpinVortexCount = 6;
// …刀先がボスの足元からこれより近い時は、向きの角が定まらないので測らない (m)。刀先の回る速さを滑らかにする時間と、
// 技が終わってから渦が収まる時間 (秒)。
constexpr float kSpinVortexMinReach = 0.8f;
constexpr float kSpinVortexRateSeconds = 0.12f;
constexpr float kSpinVortexFadeSeconds = 0.5f;
// 押す点を細かく並べ、残り煙が角ばらないようにする。
constexpr int kRingPushCount = 12;
// 斬撃 1 つが残り煙を入れる点の数と並び（判定の幅に対する位置）。
// 場の霧の域が受け取れる干渉は 32 個までなので、1 本 4 点に抑える。
constexpr int kWavePoints = 4;
constexpr float kWavePointOffsets[kWavePoints] = {-0.375f, -0.125f, 0.125f, 0.375f};
// 残り煙を入れる高さの下限（地面から m）。縦の斬撃の、地面より下の点を地面の上へ寄せる。
constexpr float kResidueFloor = 0.4f;
// 剣の霞を外側（剣先）と内側に分ける割合。剣先ほど濃い。
constexpr float kSwordOuterShare = 0.65f;
constexpr float kStrengthLimit = 10000.0f;

using FluidEmit::EmitVolume;
using HIKARI::GameProjectFluidInteractionKind;

// 渦の始まり・半径・濃さを腕ごとにずらすため、別々の周期を使う。
constexpr float kGatherArmCycleShift = 1.7f;
constexpr float kGatherArmRadiusFrequency = 2.1f;
constexpr float kGatherArmStrengthFrequency = 3.7f;
// 押しの中心を斬撃の左右へずらし、通った所に溝を残す。
constexpr float kWavePartOffsetShare = 0.6f;

// 霧の弾の残り煙のむら：弾が kTrailPatch (m) 進むごとに変わる 0〜1 の乱数（弾の id と進んだ距離から。フレームの刻みに
// 依らない）。
constexpr float kTrailPatch = 0.6f;
float TrailNoise(uint64_t id, float travelled, uint32_t salt) {
    uint32_t n = static_cast<uint32_t>(id) * 747796405u + static_cast<uint32_t>(travelled / kTrailPatch) * 2891336453u +
                 salt * 277803737u;
    n = (n ^ (n >> 16u)) * 0x7feb352du;
    n = (n ^ (n >> 15u)) * 0x846ca68bu;
    n ^= n >> 16u;
    return static_cast<float>(n & 0xffffffu) / 16777215.0f;
}

struct Emitter {
    HIKARI::WorldView& world;
    HIKARI::ObjectView object;
    Boss& boss;
    float smokePerVolume;
    uint32_t used = 0;

    // smokePerSecond は煙の単位（ヒョウタンの煙と同じ）。
    void Emit(uint64_t id, Vec3 position, float radius, float smokePerSecond, Vec3 velocity) {
        if (smokePerSecond <= 0.0f || used >= kEmitBudget || smokePerVolume <= 0.0f)
            return;
        Submit(id, position, radius, smokePerSecond / smokePerVolume / EmitVolume(radius, position.y - boss.ground.y),
               velocity);
    }

    void Send(uint64_t id, const HIKARI::GameProjectFluidInteraction& interaction) {
        FluidSubmit::Send(world, object.GetHandle(), id, interaction, boss.fluidAccepted);
    }

    void Submit(uint64_t id, Vec3 position, float radius, float strength, Vec3 velocity) {
        HIKARI::GameProjectFluidInteraction interaction{};
        interaction.kind = HIKARI::GameProjectFluidInteractionKind::Emit;
        interaction.position = position;
        // extents.y は温度。冷たい煙（0）なので昇らず、光らない。
        interaction.extents = {radius, 0.0f, 0.0f};
        interaction.direction = velocity;
        interaction.strength = std::min(kStrengthLimit, strength);
        Send(id, interaction);
        ++used;
    }
};

void EmitSwordSmoke(Emitter& emitter, const Boss& boss) {
    if (boss.fx.swordSmoke) {
        emitter.Emit(kSwordOuterId, boss.fx.swordOuter, boss.swordSmokeRadius,
                     boss.fx.swordSmokeRate * kSwordOuterShare, {});
        emitter.Emit(kSwordInnerId, boss.fx.swordInner, boss.swordSmokeRadius,
                     boss.fx.swordSmokeRate * (1.0f - kSwordOuterShare), {});
        // 振りの空気：刃が進む向き（規則の剣の構えの斬る向き）へ、刀の外側・内側の所で場の霧を押す。
        // 向きは見えている体の向き（体の回転・狙いのずれのねじり込み。刀の点 swordOuter・swordInner と同じ）。
        const Vec3 edge = RotateY(boss.swordPose.edge, BossPose::BodyYaw(boss));
        if (boss.swingPushForce > 0.0f && Length(edge) > 0.5f) {
            const Vec3 at[2] = {boss.fx.swordOuter, boss.fx.swordInner};
            for (uint64_t k = 0; k < 2; ++k) {
                const auto push = FluidSubmit::Push(GameProjectFluidInteractionKind::Force, at[k], boss.swingPushRadius,
                                                    Normalize(edge), boss.swingPushForce);
                emitter.Send(kSwingPushBase + k, push);
            }
        }
    }
}

void EmitTwoHandMist(Emitter& emitter, const Boss& boss) {
    // 両手の霧の刀：左手が柄に重なっている間、刀身に沿って（当たりの伸びた先まで）場の霧へ霧を入れる。
    if (const float hold = BossAnimBody::TwoHand(boss); hold > 0.01f && boss.animBodyTwoHandMist > 0.0f) {
        const BossSwordPoints blade = BossPose::SwordPoints(boss, boss.swordPose);
        for (uint64_t k = 0; k < kTwoHandMistPoints; ++k) {
            const float u = (static_cast<float>(k) + 0.5f) / static_cast<float>(kTwoHandMistPoints);
            emitter.Emit(kTwoHandMistBase + k, Lerp(blade.base, blade.outer, u), boss.animBodyTwoHandMistRadius,
                         boss.animBodyTwoHandMist * hold / static_cast<float>(kTwoHandMistPoints), {});
        }
    }
}

void EmitLeftHandMist(Emitter& emitter, const Boss& boss, const BossBody* look) {
    // 左手にまとう霧：骨格の体が出ている間、見えている左手の所から、手の周りを回る向きに吹き出す。
    // 変わり目の演出のクリップの間は出さない（太陽へ伸ばす手・拳の火の所に、白い霧が掛からないように）。
    if (look != nullptr && look->anim.leftHandSeen && !look->anim.cinematicLayered &&
        boss.animBodyLeftHandMist > 0.0f) {
        const float angle = kTau * kLeftHandMistTurnsPerSecond * boss.floatClock;
        const Vec3 swirl{std::cos(angle) * boss.animBodyLeftHandMistSwirl, 0.0f,
                         std::sin(angle) * boss.animBodyLeftHandMistSwirl};
        emitter.Emit(kLeftHandMistId, look->anim.leftHandWorld, boss.animBodyLeftHandMistRadius,
                     boss.animBodyLeftHandMist, swirl);
    }
}

void PullGatheringMist(Emitter& emitter, const Boss& boss, const BossBody* look) {
    // 範囲爆発の溜め：左手へ霧・火を集めている間、足元の霧と場の火を、手の真下へ地面に沿って寄せる
    // （叩きつけの爆発が、それを外へ吹き飛ばす）。手の真下を囲む輪の上から、内向きの力を並べる。
    if (look != nullptr && look->anim.leftHandSeen && look->state.accents.gatherPull > 0.0f &&
        look->bodyGatherFogPull > 0.0f) {
        const float radius = std::max(0.5f, look->bodyGatherFogPullRadius);
        const Vec3 center{look->anim.leftHandWorld.x, boss.ground.y + kBlastPushHeight, look->anim.leftHandWorld.z};
        for (int k = 0; k < kGatherPullCount; ++k) {
            const float angle = kTau * static_cast<float>(k) / static_cast<float>(kGatherPullCount);
            const Vec3 outward{std::cos(angle), 0.0f, std::sin(angle)};
            const auto pull = FluidSubmit::Push(
                GameProjectFluidInteractionKind::Force, Add(center, Mul(outward, radius)), radius, Mul(outward, -1.0f),
                look->bodyGatherFogPull * look->state.accents.gatherPull, FluidChannels::kFog | FluidChannels::kFire);
            emitter.Send(kGatherPullBase + static_cast<uint64_t>(k), pull);
        }
    }
}

void EmitGatherArms(Emitter& emitter, const Boss& boss, const BossBody* look) {
    // 範囲爆発の溜め：掌へ渦を巻いて流れ込む腕。細い注入の点を、手の真下の地面の輪から、体のまわりを巻いて
    // 掌へ滑らせる（エンジンが動いた線に沿って入れるので、球の塊ではなく細い筋になる。掲げた手は画面の上端に掛かる
    // ので、地面から昇る筋で画面の中ほどに見せる）。掌へ着いたら地面へ戻り（瞬間移動なので線は引かれない）、周ごとに
    // 始まりの向きを変える。手の域（Channel4）だけに届く。
    if (look != nullptr && look->state.accents.gatherArm > 0.0f) {
        const auto& settings = *look;
        const auto& accents = look->state.accents;
        const int arms = std::clamp(settings.bodyGatherArms, 1, kGatherArmMax);
        const float reach = std::max(kGatherArmInner + 0.1f, settings.bodyGatherArmReach);
        const float heat = accents.gatherFire ? settings.bodyGatherArmHeatFire : settings.bodyGatherArmHeatMist;
        const float floorY = boss.ground.y + kGatherArmFloor;
        const float height = std::max(0.0f, accents.gatherPoint.y - floorY);
        const float lift = std::max(0.2f, settings.bodyGatherArmLift);
        const float spread = std::clamp(settings.bodyGatherArmSpread, 0.0f, 1.0f);
        for (int k = 0; k < arms; ++k) {
            const float turn = accents.gatherPhase + static_cast<float>(k) / static_cast<float>(arms);
            const float cycle = std::floor(turn);
            const float u = turn - cycle;
            const float seed = static_cast<float>(k) * VectorMath::kGoldenAngle + cycle * kGatherArmCycleShift;
            const float ring = std::max(
                kGatherArmInner, reach * (1.0f - spread * (0.5f + 0.5f * std::sin(seed * kGatherArmRadiusFrequency))));
            const float angle = seed + kTau * settings.bodyGatherArmTurns * u;
            const float r = kGatherArmInner + (ring - kGatherArmInner) * std::pow(1.0f - u, kGatherArmCurve);
            HIKARI::GameProjectFluidInteraction emit{};
            emit.kind = HIKARI::GameProjectFluidInteractionKind::Emit;
            emit.position = {accents.gatherPoint.x + std::cos(angle) * r, floorY + height * std::pow(u, lift),
                             accents.gatherPoint.z + std::sin(angle) * r};
            emit.extents = {std::max(0.05f, settings.bodyGatherArmRadius), std::max(0.0f, heat), 0.0f};
            const float weight = std::clamp(u / kGatherArmFadeIn, 0.0f, 1.0f) *
                                 (1.0f - kGatherArmVary * (0.5f + 0.5f * std::sin(seed * kGatherArmStrengthFrequency)));
            emit.strength = std::min(kStrengthLimit, settings.bodyGatherArmStrength * accents.gatherArm * weight);
            emit.channels = FluidChannels::kHandGather;
            emitter.Send(kGatherArmBase + static_cast<uint64_t>(k), emit);
        }
    }
}

void EmitNearbySmoke(Emitter& emitter, const Boss& boss) {
    if (boss.glintFrames > 0) {
        // 構え：剣が止まり、剣先に霞が集まる（地面や画面の予告の代わり）。
        const BossSwordPoints sword = BossPose::SwordPoints(boss, boss.swordPose);
        emitter.Emit(kKamaeId, sword.outer, boss.swordSmokeRadius,
                     boss.kamaeSmoke / static_cast<float>(std::max(1, boss.kamaeSmokeFrames)) * kFramesPerSecond, {});
    }
    emitter.Emit(kBodyId, {boss.ground.x, boss.ground.y + boss.depositHeight, boss.ground.z}, boss.bodySmokeRadius,
                 boss.fx.bodySmokeRate, {});
    for (size_t i = 0; i < boss.deposits.size(); ++i) {
        const auto& deposit = boss.deposits[i];
        if (deposit.active)
            emitter.Emit(kDepositBase + i, deposit.position, deposit.radius, deposit.rate, {});
    }
}

void PushBlasts(Emitter& emitter, Boss& boss) {
    for (size_t i = 0; i < boss.blasts.size(); ++i) {
        auto& blast = boss.blasts[i];
        if (!blast.pushPending)
            continue;
        blast.pushPending = false;
        // 叩きつけの爆発は、自分の速さと半径で押す（爆発の大きさ scale は、残す霧の量にだけ使う）。
        const float speed = blast.burst ? boss.burstPush : boss.blastPush;
        if (!(speed > 0.0f))
            continue;
        // 爆発：当たった所の真下から、地面に沿って六方へ 1 回押す。半径の半分ずつで輪を作り、全体で blastPushRadius
        // まで届く。
        const float reach =
            (blast.burst ? boss.burstPushRadius * blast.burstScale : boss.blastPushRadius * blast.scale) * 0.5f;
        const Vec3 center{blast.position.x, boss.ground.y + kBlastPushHeight, blast.position.z};
        for (int k = 0; k < kBlastPushCount; ++k) {
            const float angle = kTau * static_cast<float>(k) / static_cast<float>(kBlastPushCount);
            const Vec3 direction{std::cos(angle), 0.0f, std::sin(angle)};
            const auto push = FluidSubmit::Push(GameProjectFluidInteractionKind::Impulse,
                                                Add(center, Mul(direction, reach)), reach, direction, speed);
            const uint64_t id = kBlastPushBase + i * kBlastPushCount + static_cast<uint64_t>(k);
            emitter.Send(id, push);
        }
    }
}

void PushRing(Emitter& emitter, Boss& boss) {
    for (size_t i = 0; i < boss.waves.size() && boss.ringPush > 0.0f; ++i) {
        auto& wave = boss.waves[i];
        if (!wave.active || !wave.ring ||
            (wave.pushedRadius >= 0.0f && wave.radius - wave.pushedRadius < boss.ringPushRadius))
            continue;
        // 霞の輪：広がっている輪の線の上で、足元の霧を地面に沿って外へ押す（霧そのものが輪になって広がる）。
        // 押しは 1 回きりの速さなので、輪が押す半径ぶん広がるごとに 1 回だけ入れる（毎フレーム入れると強すぎる）。
        wave.pushedRadius = wave.radius;
        // 押すたびに、向きを半分ずらす（同じ 12 方向だけを押し続けない）。
        const float turn = static_cast<int>(wave.radius / std::max(0.1f, boss.ringPushRadius)) % 2 == 0 ? 0.5f : 0.0f;
        for (int k = 0; k < kRingPushCount; ++k) {
            const float angle = kTau * (static_cast<float>(k) + turn) / static_cast<float>(kRingPushCount);
            const Vec3 direction{std::sin(angle), 0.0f, std::cos(angle)};
            const Vec3 center{wave.position.x, boss.ground.y + kBlastPushHeight, wave.position.z};
            const auto push =
                FluidSubmit::Push(GameProjectFluidInteractionKind::Impulse, Add(center, Mul(direction, wave.radius)),
                                  boss.ringPushRadius, direction, boss.ringPush);
            emitter.Send(kRingPushBase + static_cast<uint64_t>(k), push);
        }
    }
}

void PartWaveMist(Emitter& emitter, const Boss& boss) {
    // 斬撃が場の霧を割る：刃の真下の霧を、飛ぶ向きの左右へ毎フレーム 1 回ずつ押す（通った跡に溝が残り、
    // 霧が戻って埋まる）。吸い込みに捕まった斬撃は割らない（口へ引き込まれる刃に付いて行くと、吸い寄せている足元の
    // 霧を、プレイヤーの所まで押し散らし続ける）。
    for (size_t i = 0; i < boss.waves.size() && boss.wavePartPush > 0.0f && boss.wavePartRadius > 0.0f; ++i) {
        const auto& wave = boss.waves[i];
        if (!wave.active || wave.knife || wave.ring || wave.captured)
            continue;
        const Vec3 forward = FlatNormalize(wave.direction, {0.0f, 0.0f, 1.0f});
        const Vec3 side = VectorMath::FlatLeft(forward);
        for (int k = 0; k < 2; ++k) {
            const Vec3 outward = Mul(side, k == 0 ? 1.0f : -1.0f);
            const Vec3 center{wave.position.x, boss.ground.y + kBlastPushHeight, wave.position.z};
            const auto push = FluidSubmit::Push(GameProjectFluidInteractionKind::Impulse,
                                                Add(center, Mul(outward, boss.wavePartRadius * kWavePartOffsetShare)),
                                                boss.wavePartRadius, outward, boss.wavePartPush);
            const uint64_t id = kWavePartBase + i * 2 + static_cast<uint64_t>(k);
            emitter.Send(id, push);
        }
    }
}

void PartPierceMist(Emitter& emitter, const Boss& boss) {
    // 貫通の型で駆ける体が場の霧を割る：体の真下の霧を、駆ける向きの左右へ毎フレーム押す（駆けた跡に溝が残り、
    // 霧が戻って埋まる）。溝の中には、通った跡の煙（bossResidue）が薄く残る。
    if (!boss.pierce.dashing || !(boss.piercePartPush > 0.0f) || !(boss.piercePartRadius > 0.0f))
        return;
    const Vec3 forward = FlatNormalize(boss.pierce.direction, {0.0f, 0.0f, 1.0f});
    const Vec3 side = VectorMath::FlatLeft(forward);
    const Vec3 center{boss.ground.x, boss.ground.y + kBlastPushHeight, boss.ground.z};
    for (int k = 0; k < 2; ++k) {
        const Vec3 outward = Mul(side, k == 0 ? 1.0f : -1.0f);
        const auto push = FluidSubmit::Push(GameProjectFluidInteractionKind::Impulse,
                                            Add(center, Mul(outward, boss.piercePartRadius * kWavePartOffsetShare)),
                                            boss.piercePartRadius, outward, boss.piercePartPush);
        emitter.Send(kPiercePartBase + static_cast<uint64_t>(k), push);
    }
}

void SwirlSpinVortex(Emitter& emitter, Boss& boss) {
    // 回転連撃の渦：刀先がボスの周りを回る速さと向きを tick ごとに測り、技の間はその向きへ、足元の場の霧と場の火を
    // ボスの周りの輪の接線へ押して回す（少し内へ寄せて、渦が外へ散らないように）。技が終わったら収める。
    BossEffectState& fx = boss.fx;
    if (boss.tick != fx.vortexTick) {
        const float seconds =
            fx.vortexTick == 0 ? 0.0f : static_cast<float>(boss.tick - fx.vortexTick) / kFramesPerSecond;
        fx.vortexTick = boss.tick;
        const Vec3 tip = Sub(BossPose::SwordPoints(boss, boss.swordPose).outer, boss.ground);
        if (FlatLength(tip) > kSpinVortexMinReach) {
            const float angle = std::atan2(tip.z, tip.x);
            if (seconds > 0.0f && seconds < 0.5f) {
                const float turned = std::remainder(angle - fx.vortexAngle, kTau);
                const float blend = 1.0f - std::exp(-seconds / kSpinVortexRateSeconds);
                fx.vortexRate += (turned / seconds - fx.vortexRate) * blend;
            }
            fx.vortexAngle = angle;
        }
        const float full = std::max(0.1f, boss.spinVortexFullRate * kTau / 360.0f);
        const float target = boss.spinCombo.active ? std::clamp(fx.vortexRate / full, -1.0f, 1.0f) : 0.0f;
        const float settle =
            1.0f - std::exp(-seconds / (boss.spinCombo.active ? kSpinVortexRateSeconds : kSpinVortexFadeSeconds));
        fx.vortex += (target - fx.vortex) * settle;
    }
    const float amount = std::abs(fx.vortex);
    if (!(boss.spinVortexForce > 0.0f) || amount < 0.02f)
        return;
    const float radius = std::max(0.5f, boss.spinVortexRadius);
    const float turn = fx.vortex > 0.0f ? 1.0f : -1.0f;
    const float inward = std::clamp(boss.spinVortexInward, 0.0f, 1.0f);
    const Vec3 center{boss.ground.x, boss.ground.y + kBlastPushHeight, boss.ground.z};
    for (int k = 0; k < kSpinVortexCount; ++k) {
        const float angle = kTau * static_cast<float>(k) / static_cast<float>(kSpinVortexCount);
        const Vec3 outward{std::cos(angle), 0.0f, std::sin(angle)};
        // 角が増える向き（x→z）の接線。刀先の角が増えていれば、その向きへ回す。
        const Vec3 along{-outward.z * turn, 0.0f, outward.x * turn};
        const Vec3 direction = Normalize(Add(Mul(along, 1.0f - inward), Mul(outward, -inward)));
        const auto push =
            FluidSubmit::Push(GameProjectFluidInteractionKind::Force, Add(center, Mul(outward, radius)), radius * 0.6f,
                              direction, boss.spinVortexForce * amount, FluidChannels::kFog | FluidChannels::kFire);
        emitter.Send(kSpinVortexBase + static_cast<uint64_t>(k), push);
    }
}

void EmitWaveResidue(Emitter& emitter, const Boss& boss) {
    for (size_t i = 0; i < boss.waves.size(); ++i) {
        const auto& wave = boss.waves[i];
        if (!wave.active || wave.knife || wave.ring || wave.smokeRate <= 0.0f)
            continue;
        // 斬撃の本体はエフェクト（BossVisuals）が見せる。ここは通った跡に残る煙（residuePerTwoMeters）だけを、
        // 刃の waveResidueLag 後ろの地面近くへ入れる。刃のすぐ近くへ入れると、斬撃のエフェクトの域にも入って三日月が
        // 崩れる。
        const Vec3 velocity =
            Add(Mul(wave.direction, wave.speed * boss.waveSmokeDrag), {0.0f, -boss.waveSmokeSink, 0.0f});
        const Vec3 behind = Sub(wave.position, Mul(wave.direction, boss.waveResidueLag));
        for (int p = 0; p < kWavePoints; ++p) {
            Vec3 position = Add(behind, Mul(wave.across, kWavePointOffsets[p] * wave.width));
            position.y = std::clamp(position.y, boss.ground.y + kResidueFloor,
                                    boss.ground.y + std::max(kResidueFloor, boss.waveResidueHeight));
            emitter.Emit(kWaveBase + i * kWavePoints + static_cast<uint64_t>(p), position, boss.waveSmokeRadius,
                         wave.smokeRate / kWavePoints, velocity);
        }
    }
}

void EmitKnifeTrail(Emitter& emitter, const Boss& boss) {
    // ナイフ・霧の弾の残り煙：弾の真下の地面近くへ 1 点だけ入れる。弾そのもの（細い霧の尾）は、弾の
    // エフェクトの域が見せる。提出 ID は斬撃と同じ枠の 1 つ目（同じ枠に斬撃とナイフが同時に居ることは無い）。
    for (size_t i = 0; i < boss.waves.size() && boss.knifeTrailRadius > 0.0f; ++i) {
        const auto& wave = boss.waves[i];
        if (!wave.active || !wave.knife || wave.smokeRate <= 0.0f)
            continue;
        // むら：入れる所を左右へ振り、量を 0.3〜1.7 倍に強弱させる（平均は 1 倍。まっすぐで一様な白い帯にしない）。
        const Vec3 forward = FlatNormalize(wave.direction);
        const Vec3 side = VectorMath::FlatLeft(forward);
        const float sway = (TrailNoise(wave.id, wave.travelled, 1u) * 2.0f - 1.0f) * boss.knifeTrailJitter;
        const float amount = 0.3f + 1.4f * TrailNoise(wave.id, wave.travelled, 2u);
        const Vec3 at = Add({wave.position.x, boss.ground.y + kResidueFloor, wave.position.z}, Mul(side, sway));
        emitter.Emit(kWaveBase + i * kWavePoints, at, boss.knifeTrailRadius, wave.smokeRate * amount,
                     {0.0f, -boss.waveSmokeSink, 0.0f});
    }
}

} // namespace

void BossSmoke::Render(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, const BossBody* look,
                       float smokePerVolume) {
    Emitter emitter{world, object, boss, smokePerVolume};
    boss.fluidAccepted =
        FireObstacle::Submit(world, object, kFireObstacleId, boss.fireObstacleRadius, boss.fireObstacleHeight) &&
        boss.fluidAccepted;
    EmitSwordSmoke(emitter, boss);
    EmitTwoHandMist(emitter, boss);
    EmitLeftHandMist(emitter, boss, look);
    PullGatheringMist(emitter, boss, look);
    EmitGatherArms(emitter, boss, look);
    EmitNearbySmoke(emitter, boss);
    PushBlasts(emitter, boss);
    PushRing(emitter, boss);
    PartWaveMist(emitter, boss);
    PartPierceMist(emitter, boss);
    SwirlSpinVortex(emitter, boss);
    EmitWaveResidue(emitter, boss);
    EmitKnifeTrail(emitter, boss);
}

} // namespace Project_TD2_2
