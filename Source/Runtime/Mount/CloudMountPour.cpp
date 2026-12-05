#include "CloudMountPour.h"

#include <algorithm>
#include <cmath>

#include "../Common/ComponentLookup.h"
#include "../Common/FluidChannels.h"
#include "../Common/FluidSubmit.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdComponent.h"

namespace Project_TD2_2::CloudMountPour {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using namespace VectorMath;

// 口から流す霧の送り物の番号（同じ番号は前のフレームの物を置き換え、動いた分を掃いて入れる）と、その数。
constexpr uint64_t kStreamBase = 0x504F5500ull;
constexpr int kStreamPoints = 3;
// 湧く所をならす秒（手の細かい揺れを雲へ伝えない）。
constexpr float kSpotFollowSeconds = 0.15f;
// 注ぎ終えた後、雲の根を足元へ戻し切る秒。
constexpr float kReturnSeconds = 0.25f;
// 湧き切る手前で、口からの霧を細らせ始める所（湧いた割合）。
constexpr float kStreamFadeFrom = 0.8f;
// 霧を流す点を置く所（口から湧く所までの道の割合）。口のすぐ先から、落ちる途中まで。
constexpr float kStreamNear = 0.1f;
constexpr float kStreamFar = 0.7f;
// 道の先の点ほど、霧を太く・薄くする割合。
constexpr float kStreamWiden = 0.8f;
constexpr float kStreamThin = 0.4f;

bool Shown(const CloudMount& mount) {
    return mount.state == CloudMountState::Summoning || mount.state == CloudMountState::Riding;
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
    mount.pourBlend = 0.0f;
    mount.pourLift = mount.pourRise;
    mount.pourSpotValid = false;
    mount.pourAccepted = true;
}

float AppearSeconds(const CloudMount& mount) {
    return std::max(mount.scriptFlySeconds * mount.pourAppearShare, mount.cloudAppearSeconds);
}

void Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, CloudMount& mount, Vec3 feet, float dt) {
    // 乗るまで（注いでいる間と、注ぎ終えて足元で待っている間）は雲を上げておき、乗ったら戻す。
    if (!Shown(mount)) {
        mount.pourSpotValid = false;
        mount.pourLift = 0.0f;
    } else if (!mount.scriptWaiting && !mount.scriptPour) {
        const float step = mount.pourRiseSeconds > 0.0f ? std::fabs(mount.pourRise) * dt / mount.pourRiseSeconds
                                                        : std::fabs(mount.pourLift);
        mount.pourLift =
            mount.pourLift > 0.0f ? std::max(0.0f, mount.pourLift - step) : std::min(0.0f, mount.pourLift + step);
    }
    Vec3 mouth{};
    Vec3 aim{};
    if (!mount.scriptPour || !Shown(mount) || mount.cloudAppear >= 1.0f || !Mouth(mouth, aim)) {
        // 注ぎ終えた・消えた・ひょうたんが無い：雲の根を足元へ戻し切る。
        mount.scriptPour = false;
        mount.pourBlend = kReturnSeconds > 0.0f ? std::min(1.0f, mount.pourBlend + dt / kReturnSeconds) : 1.0f;
        return;
    }
    // 湧く所：口の向きへ少し進めた先の地面。足元から pourReach より離さない。
    const Vec3 ahead = Normalize({aim.x, 0.0f, aim.z}, {0.0f, 0.0f, 0.0f});
    Vec3 flat{mouth.x + ahead.x * mount.pourAhead - feet.x, 0.0f, mouth.z + ahead.z * mount.pourAhead - feet.z};
    const float away = Length(flat);
    if (away > mount.pourReach && away > 0.0f)
        flat = Scale(flat, mount.pourReach / away);
    const Vec3 spot{feet.x + flat.x, feet.y, feet.z + flat.z};
    mount.pourSpot = mount.pourSpotValid ? Lerp(mount.pourSpot, spot, ExpFollow(dt, kSpotFollowSeconds)) : spot;
    mount.pourSpotValid = true;
    const float from = std::clamp(mount.pourSlideFrom, 0.0f, 0.99f);
    mount.pourBlend = Smoothstep(Clamp01((mount.cloudAppear - from) / (1.0f - from)));

    // 口から湧く所へ、細い霧を流す。湧き切る手前で細らせる。
    const float fade = 1.0f - Smoothstep(Clamp01((mount.cloudAppear - kStreamFadeFrom) / (1.0f - kStreamFadeFrom)));
    const float strength = mount.pourStreamStrength * fade;
    if (strength <= 0.0f)
        return;
    const Vec3 target = Root(mount, feet);
    const Vec3 along = Normalize(Difference(target, mouth), aim);
    // 出だしは口の向き、先は湧く所へ落ちる向き。
    for (int index = 0; index < kStreamPoints; ++index) {
        const float t = kStreamPoints > 1 ? static_cast<float>(index) / static_cast<float>(kStreamPoints - 1) : 0.0f;
        HIKARI::GameProjectFluidInteraction emit{};
        emit.kind = HIKARI::GameProjectFluidInteractionKind::Emit;
        emit.position = Lerp(mouth, target, Lerp(kStreamNear, kStreamFar, t));
        emit.extents = {mount.pourStreamRadius * (1.0f + kStreamWiden * t), 0.0f, 0.0f};
        emit.direction = Scale(Normalize(Lerp(aim, along, t), along), mount.pourStreamSpeed);
        emit.strength = strength * (1.0f - kStreamThin * t);
        emit.channels = FluidChannels::kNimbus;
        FluidSubmit::Send(world, owner.GetHandle(), kStreamBase + static_cast<uint64_t>(index), emit,
                          mount.pourAccepted);
    }
}

float Amount(const CloudMount& mount) {
    return mount.scriptPour ? std::pow(Clamp01(mount.cloudAppear), std::max(mount.pourAppearPower, 0.05f))
                            : mount.cloudAppear;
}

Vec3 Root(const CloudMount& mount, Vec3 root) {
    if (!mount.pourSpotValid)
        return root;
    const Vec3 at = mount.pourBlend >= 1.0f ? root : Lerp(mount.pourSpot, root, mount.pourBlend);
    return {at.x, at.y + mount.pourLift, at.z};
}

} // namespace Project_TD2_2::CloudMountPour
