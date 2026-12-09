#include "FinalChaseBlur.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "../Common/ComponentLookup.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdComponent.h"
#include "../Mount/CloudMountSpeedFx.h"
#include "../Player/Player.h"
#include "../Player/PlayerLook.h"

namespace Project_TD2_2::FinalChaseBlur {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Dot;

// 出し元の番号と優先度（筋斗雲の速度感 FlightSpeed（0）より上：飛ぶ区間はこちらに替える。ひょうたん・大蛇の画面の効果
// （5〜7）より下）。
constexpr uint64_t kSource = 0x5444324B05ull;
constexpr int32_t kPriority = 1;
// 流さない模型の分類の印：プレイヤー（ここで付ける）と、ひょうたん（覚醒の光 GourdAwakenFx と同じ印。こちらも付ける）。
constexpr uint32_t kPlayerGroup = 1u << 5u;
constexpr uint32_t kGourdGroup = 1u << 4u;
// 流れの長さの基準のフレームの長さ（60 Hz。フレームの速さが変わっても、ぶれの長さは同じに見せる）。
constexpr float kReferenceFrameSeconds = 1.0f / 60.0f;
// フレームの長さの下限（秒。止めの間の極端に短いフレームで倍率が跳ねないように）。
constexpr float kMinimumFrameSeconds = 1.0f / 240.0f;
// 守る楕円：プレイヤーの体の中心からこの分だけ下（雲の中心）に置き、縁のぼかし（半径に対する割合）、内で流れを弱める割合。
constexpr float kGuardDrop = 0.5f;
constexpr float kGuardFeather = 0.6f;
constexpr float kGuardKeep = 0.7f;
// 効果資産 ChaseBlur.hposteffect の、コードが毎フレーム送る slot（0〜5。6 は資産の値のまま）。
constexpr uint32_t kAllChannels = 1u | 2u | 4u | 8u;
constexpr uint32_t kSentSlots = 6u;
// 雲海の面までの高さの下限 (m。面のすぐ上・中では、流れが大きくなりすぎる)。
constexpr float kMinimumDeckHeight = 6.0f;

void SetMasks(bool on) {
    const auto apply = [on](HIKARI::ObjectView object, uint32_t group) {
        if (on)
            (void)object.GetModel().SetPostGroupMask(group);
        else
            (void)object.GetModel().ClearPostGroupMask();
    };
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) { apply(object, kPlayerGroup); });
    ComponentLookup::ForEachGame<PlayerLook>(
        [&](HIKARI::ObjectView object, PlayerLook&) { apply(object, kPlayerGroup); });
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView object, Gourd&) { apply(object, kGourdGroup); });
}

// プレイヤーの体の中心（見つからなければ false）。
bool PlayerCenter(Vec3& out) {
    bool found = false;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) {
        HIKARI::GameProjectTransform transform{};
        if (found || !object.GetWorldTransform(transform))
            return;
        found = true;
        out = transform.position;
    });
    return found;
}

} // namespace

void Submit(HIKARI::WorldView& world, FinalEnding& ending, float amount, float unscaledSeconds) {
    FinalChaseBlurState& chase = ending.state.chase;
    HIKARI::GameProjectCameraViewSnapshot snapshot{};
    CloudMountSpeedFxView view{};
    if (!CloudMountSpeedFx::ReadView(world, snapshot, view)) {
        chase.hasPrevious = false;
        return;
    }
    const bool on = amount > 0.0f && ending.endingChaseProfile.IsSet();
    if (on != chase.masked) {
        SetMasks(on);
        chase.masked = on;
    } else if (on) {
        SetMasks(true); // 実行時の分類は世界を作り直すと消えるので、出す間は毎フレーム入れる。
    }
    if (on && chase.hasPrevious) {
        // 今のカメラの視線 (ndc.x·a, ndc.y·b, 1) を、前のカメラの「右 / (tan·横縦比)・上 / tan・前」の 3 軸で量る行列。
        const float tanNow = view.tanHalfFov;
        const float a = tanNow * view.aspect;
        const float b = tanNow;
        const Vec3 rows[3] = {VectorMath::Scale(chase.right, 1.0f / std::max(chase.tanHalfFov * chase.aspect, 1.0e-4f)),
                              VectorMath::Scale(chase.up, 1.0f / std::max(chase.tanHalfFov, 1.0e-4f)), chase.forward};
        const Vec3 moved = VectorMath::Difference(view.eye, chase.eye);
        HIKARI::GameProjectActionPostFrameRequest request{};
        request.sourceId = kSource;
        request.priority = kPriority;
        const float shutter = std::clamp(ending.endingChaseShutter, 0.0f, 360.0f) / 360.0f;
        const float frame = std::max(unscaledSeconds, kMinimumFrameSeconds);
        const float scale = shutter * (kReferenceFrameSeconds / frame) * amount;
        request.values[0] = {scale, std::max(ending.endingChaseMaxPixels, 0.0f),
                             static_cast<float>(kPlayerGroup | kGourdGroup), 1.0f};
        for (int k = 0; k < 3; ++k)
            request.values[1 + k] = {a * Dot(rows[k], view.right), b * Dot(rows[k], view.up),
                                     Dot(rows[k], view.forward), Dot(rows[k], moved)};
        float guardU = 0.5f;
        float guardV = 0.5f;
        float guardRadius = 0.0f;
        Vec3 center{};
        if (ending.endingChaseGuardRadius > 0.0f && PlayerCenter(center)) {
            center.y -= kGuardDrop;
            if (!CloudMountSpeedFx::SphereOnScreen(view, center, ending.endingChaseGuardRadius, guardU, guardV,
                                                   guardRadius))
                guardRadius = 0.0f;
        }
        request.values[4] = {snapshot.lens.nearClip, snapshot.lens.farClip, guardU, guardV};
        request.values[5] = {guardRadius, kGuardFeather, kGuardKeep, 0.0f};
        for (uint32_t slot = 0; slot < kSentSlots; ++slot)
            request.channelMasks[slot] = kAllChannels;
        // 奥行きの形（行動の後処理は画面の深さを読めない）：カメラの下の雲海の面までの高さと、空気の球の半径。取り出しの数
        // （同じ枠の x）は効果の既定のまま。
        request.values[6] = {0.0f, 0.0f, std::max(view.eye.y - ending.endingChaseDeckAltitude, kMinimumDeckHeight),
                             std::max(ending.endingChaseAirRadius, 0.0f)};
        request.channelMasks[6] = 4u | 8u;
        request.values[7] = {a * view.right.y, b * view.up.y, view.forward.y, 0.0f};
        request.channelMasks[7] = kAllChannels;
        (void)world.GetPresentationVfx().SubmitActionPostProfile(std::string_view(ending.endingChaseProfile.guid),
                                                                 request);
    }
    chase.hasPrevious = true;
    chase.eye = view.eye;
    chase.forward = view.forward;
    chase.right = view.right;
    chase.up = view.up;
    chase.tanHalfFov = view.tanHalfFov;
    chase.aspect = view.aspect;
}

void Stop(FinalEnding& ending) {
    FinalChaseBlurState& chase = ending.state.chase;
    if (chase.masked)
        SetMasks(false);
    chase = FinalChaseBlurState{};
}

} // namespace Project_TD2_2::FinalChaseBlur
