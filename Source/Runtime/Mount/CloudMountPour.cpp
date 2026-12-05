#include "CloudMountPour.h"

#include <algorithm>
#include <cmath>

#include "../Common/ComponentLookup.h"
#include "../Common/FluidChannels.h"
#include "../Common/FluidSubmit.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "../Gourd/GourdComponent.h"

namespace Project_TD2_2::CloudMountPour {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using namespace VectorMath;

// 注ぐ所の域の資産の入力（資産側の契約。資産は同じ名前の入力を持つ）。gather＝溜まった煙を雲の形に盛り上げる源の量
// （0〜1）、release＝注ぎ終えた後、残った煙の山をほどいて消す間（bool）。
constexpr const char* kGatherInput = "input.gather";
constexpr const char* kReleaseInput = "input.release";
// 口から流す煙の送り物の番号（同じ番号は前のフレームの物を置き換え、動いた分を掃いて入れる）。
constexpr uint64_t kStreamBase = 0x504F5500ull;
// 煙を出す点：口と、口の向きへ進めた先 (m)。出どころを口のすぐ先まで続けて、出てすぐの煙が粒にちぎれないようにする
// （見た目の調整ではなく、注入の継ぎ目を埋めるための並び）。
constexpr float kStreamAlong[] = {0.0f, 0.12f, 0.30f};
// 口が下を向いている割合（口の向きの下向きの成分）：これより上を向いている間は煙を出さず、kPourDownFull で全部出す。
// 呼んだ直後は、ひょうたんがまだ背中から手へ移る途中で、口が上を向いている（そのまま出すと、煙が頭の上へ噴き上がる）。
constexpr float kPourDownFrom = 0.05f;
constexpr float kPourDownFull = 0.3f;

bool Shown(const CloudMount& mount) {
    return mount.state == CloudMountState::Summoning || mount.state == CloudMountState::Riding;
}

// 注ぎの進み具合 progress（注ぐ長さに対する割合）が from で 0、1 で 1 になる、両端でゆるむ割合。
float RiseFrom(float progress, float from) {
    const float start = std::clamp(from, 0.0f, 0.99f);
    return Smoothstep((progress - start) / (1.0f - start));
}

// プレイヤーが持っているひょうたんの口（描く位置）と、口の向き。無ければ false。
bool Mouth(Vec3& mouth, Vec3& aim) {
    bool found = false;
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        if (found || !gourd.enabled)
            return;
        found = true;
        mouth = gourd.drawMouthPosition;
        aim = gourd.drawAimDirection;
    });
    return found;
}

} // namespace

void Begin(CloudMount& mount) {
    mount.pourLift = mount.pourRise;
    mount.pourAccepted = true;
}

float AppearSeconds(const CloudMount& mount) { return std::max(mount.scriptFlySeconds, mount.cloudAppearSeconds); }

float Amount(const CloudMount& mount) {
    return mount.scriptPour ? RiseFrom(mount.cloudAppear, mount.pourCloudFrom) : mount.cloudAppear;
}

namespace {

// 注ぐ所の流体の域：注ぎ始めに足元の地面へ、雲と同じ向きで置き、動かさない（落ちた煙は、世界のその場に溜まる）。
// 注いでいる間は、溜まった煙を雲の形に盛り上げる源の量を送る。注ぎ終えたら、残った煙の山をほどいて消させ、
// pourLingerSeconds 後に止める。
void StepField(HIKARI::WorldView& world, CloudMount& mount, Vec3 feet, HIKARI::GameProjectQuaternion heading,
               float dt) {
    if (!mount.pourEffect.IsSet())
        return;
    if (mount.scriptPour) {
        if (!mount.pourVfx.IsValid()) {
            mount.pourVfxAt.position = {feet.x, feet.y + mount.pourFloorOffset, feet.z};
            mount.pourVfxAt.rotation = heading;
        }
        mount.pourVfxIdle = 0.0f;
    } else {
        if (!mount.pourVfx.IsValid())
            return;
        mount.pourVfxIdle += dt;
        if (mount.pourVfxIdle >= mount.pourLingerSeconds) {
            world.GetVfx().Stop(mount.pourVfx);
            mount.pourVfx = {};
            return;
        }
    }
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kGatherInput,
                            mount.scriptPour ? RiseFrom(mount.cloudAppear, mount.pourGatherFrom) : 0.0f);
    VfxParameters::SetBool(parameters, kReleaseInput, !mount.scriptPour);
    const bool playing = mount.pourVfx.IsValid();
    if (!VfxPlayback::PlayOrUpdate(world, mount.pourVfx, mount.pourEffect, mount.pourVfxAt, parameters) && playing)
        mount.pourVfx = {};
}

} // namespace

void Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, CloudMount& mount, Vec3 feet,
          HIKARI::GameProjectQuaternion heading, float dt) {
    // 乗るまで（注いでいる間と、注ぎ終えて足元で待っている間）は雲を上げておき、乗ったら戻す。
    if (!Shown(mount)) {
        mount.pourLift = 0.0f;
    } else if (!mount.scriptWaiting && !mount.scriptPour) {
        const float step = mount.pourRiseSeconds > 0.0f ? std::fabs(mount.pourRise) * dt / mount.pourRiseSeconds
                                                        : std::fabs(mount.pourLift);
        mount.pourLift =
            mount.pourLift > 0.0f ? std::max(0.0f, mount.pourLift - step) : std::min(0.0f, mount.pourLift + step);
    }
    Vec3 mouth{};
    Vec3 aim{};
    // 注ぐのは、呼んでから乗るまでの、注ぐ長さの間。乗った・消えた・ひょうたんが無い時は、そこで終える。終えた時は、
    // 注ぎの進み具合だった cloudAppear を、その時に見えていた雲の量へ直す（続きは、ふだんの出し入れが量として進める。
    // 途中で終えても、雲が急に現れない）。
    if (mount.scriptPour &&
        (mount.state != CloudMountState::Summoning || mount.cloudAppear >= 1.0f || !Mouth(mouth, aim))) {
        mount.cloudAppear = Amount(mount);
        mount.scriptPour = false;
    }
    StepField(world, mount, feet, heading, dt);
    if (!mount.scriptPour || !mount.pourVfx.IsValid())
        return;
    // 口から、重い煙を細く流す。出どころは口と一緒に動くが、出た煙は域の中を落ちて、その場に溜まる。始めは細く薄い煙が
    // 漏れ、すぐに勢いよく出て、注ぎ終わりの手前で細る。
    const float elapsed = mount.cloudAppear * AppearSeconds(mount);
    const float swell = Smoothstep((elapsed - mount.pourWispSeconds) / std::max(0.01f, mount.pourSwellSeconds));
    const float fadeFrom = std::min(mount.pourStreamFadeFrom, 0.99f);
    const float fade = 1.0f - Smoothstep((mount.cloudAppear - fadeFrom) / (1.0f - fadeFrom));
    const float tilted = Smoothstep((-aim.y - kPourDownFrom) / (kPourDownFull - kPourDownFrom));
    const float strength = mount.pourStreamStrength * Lerp(mount.pourWispShare, 1.0f, swell) * fade * tilted;
    if (strength <= 0.0f)
        return;
    const float radius = mount.pourStreamRadius * Lerp(mount.pourWispRadiusShare, 1.0f, swell);
    const Vec3 velocity = Scale(aim, mount.pourStreamSpeed);
    uint64_t instance = kStreamBase;
    for (const float along : kStreamAlong) {
        HIKARI::GameProjectFluidInteraction emit{};
        emit.kind = HIKARI::GameProjectFluidInteractionKind::Emit;
        emit.position = Add(mouth, Scale(aim, along));
        emit.extents = {radius, 0.0f, 0.0f};
        emit.direction = velocity;
        emit.strength = strength;
        emit.channels = FluidChannels::kNimbusPour;
        FluidSubmit::Send(world, owner.GetHandle(), instance++, emit, mount.pourAccepted);
    }
}

Vec3 Root(const CloudMount& mount, Vec3 root) { return {root.x, root.y + mount.pourLift, root.z}; }

} // namespace Project_TD2_2::CloudMountPour
