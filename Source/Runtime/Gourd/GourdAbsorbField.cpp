#include "GourdAbsorbField.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/FluidView.h"
#include "../Common/FluidChannels.h"
#include "../Common/FluidSubmit.h"
#include "../Common/VectorMath.h"
#include "../Player/PlayerRules.h"
#include "GourdRules.h"

namespace Project_TD2_2 {
namespace {

using VectorMath::Add;
using VectorMath::Difference;
using VectorMath::Normalize;
using VectorMath::Scale;
using Vec3 = HIKARI::GameProjectFloat3;
using Kind = HIKARI::GameProjectFluidInteractionKind;

// 同じ所有者の中で力を識別する。1 は口元の回収、2 からが霧を運ぶ力（どちらも消した量を ReadRemoved が読む）。
constexpr uint64_t kSinkInstance = 1;
constexpr uint64_t kGatherInstanceBase = 2;
// 消した量を読む枠：0 は口元、1 は口の上、2 からは霧を運ぶ力。
constexpr size_t kRemovedFixedSlots = 2;
using VectorMath::kRadiansPerDegree;
using VectorMath::kTau;
// 奥の輪ほど、運ぶ流れを少し太くする（輪 1 つごとの増し分）。
constexpr float kRingGrowth = 0.15f;
// いちばん手前の輪の筋の数（片側）と、それより奥の輪の筋の数（片側）。奥ほど扇が広いので筋を増やす。
constexpr int kNearLanes = 1;
constexpr int kFarLanes = 2;
// 火の域の枠を残すため、手前の輪の中央だけ火にも届かせる。
constexpr int kFireRings = 2;
// 満杯で吸えない時に、霧を寄せる流れを弱める倍率（そよ風だけ残す）。
constexpr float kFullFlowScale = 0.15f;
// 霧を温める注入の ID。口元 1 か所と地面に沿った 3 か所を連番で出す。
constexpr uint64_t kGlowInstanceBase = 60;
// 口の上で霧を回収する力の ID（消した霧を読み取る）。
constexpr uint64_t kCatchInstance = 50;
// 捕まえた斬撃を飲み込む口の力の ID（消した霧を煙に数えない）。
constexpr uint64_t kSwallowInstance = 70;
// 満杯で吸えない時に、口の前の霧を押し戻す噴きの力の ID（霧を消さない）。
constexpr uint64_t kPushBackInstance = 80;
// 地面に沿って温める場所の数。口から遠いほど広く、ぬるくする（1 か所ごとの半径の増し分と、温度の減り分）。
constexpr int kGlowGroundSpots = 3;
constexpr float kGlowRadiusGrowth = 0.5f;
constexpr float kGlowHeatDrop = 0.26f;

struct Field {
    HIKARI::WorldView& world;
    HIKARI::ObjectView object;
    Gourd& gourd;
    uint32_t channels = FluidChannels::kFog;
    uint64_t instance = kGatherInstanceBase;
    // 火の域にも届ける力に足すチャンネル（0 なら火には届けない）。
    uint32_t fire = 0u;

    // absorption は、この力の半径の中の霧が運ばれながら消える率 [1/s]（消した量は ReadRemoved が数える）。
    // toFire：場の火の域にも届ける。火の域が受け取れる数は限られるので、口に近い力だけに付ける。
    void Push(Vec3 position, float radius, Vec3 direction, float strength, float absorption, bool toFire = false) {
        if (strength <= 0.0f || radius <= 0.0f)
            return;
        auto force =
            FluidSubmit::Push(Kind::Force, position, radius, direction, strength, channels | (toFire ? fire : 0u));
        // 消した量を読めない番号の力では、霧を消さない（数えられない霧を場から減らさない）。
        const size_t slot = kRemovedFixedSlots + static_cast<size_t>(instance - kGatherInstanceBase);
        force.absorption = slot < gourd.removedByForce.size() ? absorption : 0.0f;
        Send(instance++, force);
    }

    void Send(uint64_t id, const HIKARI::GameProjectFluidInteraction& interaction) {
        FluidSubmit::Send(world, object.GetHandle(), id, interaction, gourd.fluidAccepted);
        ++gourd.fluidSubmissions;
    }
};

void GatherFan(Field& field, float seconds, float flow, float absorption) {
    const Gourd& gourd = field.gourd;
    const Vec3 forward = PlayerRules::FlatNormalize(gourd.drawAimDirection, {0.0f, 0.0f, 1.0f});
    const Vec3 right = VectorMath::FlatLeft(forward);
    // 扇の中心はヒョウタンの真下、霧の行き先は口の前の足元。
    const Vec3 foot = gourd.drawSinkPosition;
    const Vec3 base{gourd.drawPosition.x, foot.y, gourd.drawPosition.z};
    const float fan = gourd.gatherFanDegrees * kRadiansPerDegree;
    const float start = gourd.absorbForwardDistance;
    const float range = std::max(start, gourd.gatherRange);
    const int rings = std::max(1, gourd.gatherRings);
    Vec3 inner = foot;
    for (int ring = 1; ring <= rings; ++ring) {
        const float fraction = static_cast<float>(ring) / static_cast<float>(rings);
        const float distance = start + (range - start) * fraction;
        // 奥から手前へ進む脈：位相を距離で遅らせるので、濃淡の帯が口へ向かって流れて見える。
        const float pulse =
            1.0f + gourd.gatherPulse * std::sin(kTau * (gourd.gatherPulseFrequency * seconds + distance / range));
        const float strength = gourd.gatherStrength * flow * pulse * (1.0f + (gourd.gatherFarScale - 1.0f) * fraction);
        const float radius = gourd.gatherRadius * (1.0f + kRingGrowth * static_cast<float>(ring));
        const int lanes = ring == 1 ? kNearLanes : kFarLanes;
        for (int lane = -lanes; lane <= lanes; ++lane) {
            const float angle = fan * static_cast<float>(lane) / static_cast<float>(lanes);
            const Vec3 outward = Add(Scale(forward, std::cos(angle)), Scale(right, std::sin(angle)));
            const Vec3 position = Add(base, Scale(outward, distance));
            // 一つ手前の輪の中心線へ向けて絞り込み、横向きの成分で渦を巻かせる。
            const Vec3 inward = Normalize(Difference(inner, position), Scale(outward, -1.0f));
            const Vec3 tangent = VectorMath::FlatLeft(inward);
            field.Push(position, radius, Normalize(Add(inward, Scale(tangent, gourd.gatherSwirl)), inward), strength,
                       absorption, ring <= kFireRings && std::abs(lane) <= 1);
        }
        inner = Add(base, Scale(forward, distance));
    }
}

void Lift(Field& field, float flow) {
    const Gourd& gourd = field.gourd;
    const Vec3 foot = gourd.drawSinkPosition;
    field.Push(foot, gourd.gatherRadius, Normalize(Difference(gourd.drawMouthPosition, foot), {0.0f, 1.0f, 0.0f}),
               gourd.gatherStrength * gourd.gatherLift * flow, 0.0f, true);
}

// 温度だけを入れて、口へ向かう霧を青緑に光らせる。煙の量は増やさない。
void Glow(Field& field) {
    const Gourd& gourd = field.gourd;
    const Vec3 forward = PlayerRules::FlatNormalize(gourd.drawAimDirection, {0.0f, 0.0f, 1.0f});
    const Vec3 base{gourd.drawPosition.x, gourd.drawSinkPosition.y, gourd.drawPosition.z};
    for (int i = 0; i <= kGlowGroundSpots; ++i) {
        // 0 は口元。1 以降は地面に沿って、absorbGlowReach ごとに奥へ置く。
        const float step = static_cast<float>(i);
        HIKARI::GameProjectFluidInteraction heat{};
        heat.kind = Kind::Emit;
        heat.position = i == 0 ? gourd.drawMouthPosition : Add(base, Scale(forward, gourd.absorbGlowReach * step));
        heat.extents = {gourd.absorbGlowRadius * (1.0f + kGlowRadiusGrowth * step),
                        gourd.absorbGlowHeat * std::max(0.0f, 1.0f - kGlowHeatDrop * step), 0.0f};
        field.Send(kGlowInstanceBase + static_cast<uint64_t>(i), heat);
    }
}

// 口を越えて上へ抜ける霧を、流れを作らずに回収する。
void CatchAbove(Field& field) {
    const Gourd& gourd = field.gourd;
    const Vec3 position{gourd.drawMouthPosition.x, gourd.drawMouthPosition.y + gourd.absorbCatchHeight,
                        gourd.drawMouthPosition.z};
    auto above = FluidSubmit::Push(Kind::Force, position, gourd.absorbCatchRadius, {}, 0.0f, field.channels);
    above.absorption = gourd.absorbCatchRate;
    field.Send(kCatchInstance, above);
}

void Sink(Field& field, bool blocked) {
    const Gourd& gourd = field.gourd;
    auto sink = FluidSubmit::Push(Kind::Force, gourd.drawMouthPosition, gourd.absorbRadius, {},
                                  blocked ? 0.0f : -gourd.absorbStrength, field.channels | field.fire);
    sink.absorption = blocked ? 0.0f : gourd.absorption;
    field.Send(kSinkInstance, sink);
}

} // namespace

bool GourdAbsorbField::ReadRemoved(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd,
                                   double& outTotal) {
    const HIKARI::FluidView fluid = world.GetFluid();
    outTotal = gourd.removedSum;
    for (size_t slot = 0; slot < gourd.removedByForce.size(); ++slot) {
        const uint64_t instance = slot == 0   ? kSinkInstance
                                  : slot == 1 ? kCatchInstance
                                              : kGatherInstanceBase + (slot - kRemovedFixedSlots);
        double total = 0.0;
        if (!fluid.GetRemovedSmoke(object.GetHandle(), instance, total).Succeeded())
            return false;
        // 最後の提出から 120 フレーム経つと、力の累計は 0 から数え直される。
        double& last = gourd.removedByForce[slot];
        // 口元と口の上で消した霧は全部、扇の中で運びながら消した霧は gatherSmokeShare の割合だけを煙に数える。
        const double share =
            slot < kRemovedFixedSlots ? 1.0 : static_cast<double>(VectorMath::Clamp01(gourd.gatherSmokeShare));
        gourd.removedSum += share * (total >= last ? total - last : total);
        last = total;
    }
    outTotal = gourd.removedSum;
    return true;
}

void GourdAbsorbField::SubmitSwallow(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd) {
    if (!(gourd.swallowRadius > 0.0f))
        return;
    // 半径の外の霧も口へ流れるよう、向きのない負の力を斬撃の域へ出す。
    auto swallow = FluidSubmit::Push(Kind::Force, gourd.drawMouthPosition, gourd.swallowRadius, {},
                                     -std::max(0.0f, gourd.swallowStrength), FluidChannels::kSlash);
    swallow.absorption = std::max(0.0f, gourd.swallowAbsorption);
    FluidSubmit::Send(world, object.GetHandle(), kSwallowInstance, swallow, gourd.fluidAccepted);
    ++gourd.fluidSubmissions;
}

void GourdAbsorbField::SubmitPushBack(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd) {
    const int frames = std::max(1, gourd.blockedPuffFrames);
    const float strength =
        gourd.blockedPuffStrength * static_cast<float>(gourd.blockedPuffLeft) / static_cast<float>(frames);
    if (!(strength > 0.0f) || !(gourd.blockedPuffRadius > 0.0f))
        return;
    // 場の霧を、口の前へ押し戻す（口のエフェクトの域は場の注入と力を受けないので、押すのは場の霧だけ）。
    const Vec3 position = Add(gourd.drawMouthPosition, Scale(gourd.drawAimDirection, gourd.blockedPuffReach));
    const auto push =
        FluidSubmit::Push(Kind::Force, position, gourd.blockedPuffRadius, gourd.drawAimDirection, strength,
                          FluidChannels::kFog | (gourd.serpentMistTicks > 0 ? FluidChannels::kSerpentMist : 0u));
    FluidSubmit::Send(world, object.GetHandle(), kPushBackInstance, push, gourd.fluidAccepted);
    ++gourd.fluidSubmissions;
}

void GourdAbsorbField::Submit(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, float seconds) {
    const bool blocked = GourdRules::IsBlocked(gourd);
    const float flow = blocked ? kFullFlowScale : 1.0f;
    const float absorption = blocked ? 0.0f : gourd.gatherAbsorption;
    Field field{world, object, gourd};
    // 大蛇の技の煙（別の通り道の域）も、場の霧と同じに吸う。
    if (gourd.serpentMistTicks > 0)
        field.channels |= FluidChannels::kSerpentMist;
    field.fire = blocked ? 0u : FluidChannels::kFire;
    if (gourd.gatherStrength > 0.0f) {
        GatherFan(field, seconds, flow, absorption);
        Lift(field, flow);
    }
    if (gourd.absorbGlowHeat > 0.0f && !blocked)
        Glow(field);
    if (gourd.absorbCatchRadius > 0.0f && gourd.absorbCatchRate > 0.0f && !blocked)
        CatchAbove(field);
    Sink(field, blocked);
}

} // namespace Project_TD2_2
