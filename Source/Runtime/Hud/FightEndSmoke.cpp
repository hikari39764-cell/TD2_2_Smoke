#include "FightEndSmoke.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraViewSnapshot.h"
#include "HIKARI/Project/UiView.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FluidChannels.h"
#include "../Common/FluidSubmit.h"
#include "../Common/GameLog.h"
#include "../Common/UiLayout.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "../Player/FeedbackCamera.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"
#include "FightEndScreen.h"

namespace Project_TD2_2::FightEndSmoke {
namespace {

using VectorMath::Add;
using VectorMath::Difference;
using VectorMath::Scale;
using VectorMath::Vec3;

// 字の霧の域（WinWordSmoke の Word Domain）が受ける通り道。大蛇の体の煙と同じ Channel5 を借りる（通り道は 8 本とも
// 埋まっている）。勝ちの画面の時は、大蛇の域も登場の舞台の域ももう無いので、互いに届かない。
constexpr uint32_t kWordChannel = FluidChannels::kSerpentBody;
// 字の模型（Assets/Models/WinWord）の、絵の横幅全体の長さ (m)。模型を作り直したら合わせる。
constexpr float kModelWidth = 12.0f;
// 霧の資産の源が動き出すまでの秒（資産の startDelay と同じ。生まれた域の初めの煙を消す間）。
constexpr float kSourceDelay = 0.3f;
// 字へ飛び込む煙の筋：本数、太さ (m)、熱。細い筋を多くして、太い管に見せない。
constexpr int kStreamCount = 22;
constexpr float kStreamRadius = 0.45f;
constexpr float kStreamHeat = 0.15f;
// 筋の出どころ：字の周りの楕円の半径 (m) と、手前へ散らす幅 (m)。資産の域（24 × 14 × 3 m。縁の 2.5 m は吸い込みの帯）の内側に収める。
// 行き先：字の中で散らす幅 (m)。
constexpr float kStartRadiusX = 9.0f;
constexpr float kStartRadiusY = 4.2f;
constexpr float kStartDepthMin = 0.1f;
constexpr float kStartDepthMax = 1.1f;
constexpr float kTargetSpreadX = 4.2f;
constexpr float kTargetSpreadY = 1.6f;
// 筋ごとの出だしの遅れの最大（集める秒に対する割合）。着く時をずらして、そろった動きに見せない。
constexpr float kStreamStagger = 0.3f;
// 筋の道の横ぶれ：幅 (m) と、着くまでに揺れる回数。
constexpr float kStreamWaver = 0.7f;
constexpr float kStreamWaverTurns = 1.6f;
// 出した煙に持たせる速さの、筋の速さに対する割合と、筋の速さを量る進みの幅（集める間を 1）。
constexpr float kStreamCarry = 1.0f;
constexpr float kStreamVelocityStep = 0.01f;
// 筋の進みの曲がり（1 で等速、大きいほど後で速い）と、出始めに濃くしていく進みの幅。
constexpr float kStreamEase = 1.4f;
constexpr float kStreamFadeIn = 0.25f;
// 筋を細くし始める進みと、出すのをやめる進み。筋は字の周りの箱へ飛び込み、箱の吸い込み（input.clear）で消える。
// 通った跡は、集める間の域の薄め（input.fade）が消す（線として残さない）。
constexpr float kStreamFadeFrom = 0.5f;
constexpr float kStreamStop = 0.8f;
// 集める間の段取り（集める間の進み 0〜1）：
//   字の周りの吸い込み（input.clear）を入れる進み。字の形の外に煙を溜めない（筋の煙を字の塊にしない）。
//   字の形の中の煙（input.fill）を足し始める進みと最大。筋が飛び込むにつれて字が濃くなる。叩きつけの後は、金の字の
//   後ろに薄く残す量。
//   字の縁をはっきりさせる寄せ（input.snap）を入れる進み。
constexpr float kClearFrom = 0.2f;
constexpr float kFillGatherFrom = 0.3f;
constexpr float kFillGather = 0.5f;
constexpr float kFillHold = 0.2f;
// 叩きつけの後、字の形の中の煙を足し終えるまでの秒（金の字の後ろの煙を消していき、域に薄いもやを溜めない）。
constexpr float kFillHoldSeconds = 0.5f;
constexpr float kSnapFrom = 0.5f;
// 叩きつけ：字の真ん中の楕円から外へ吹き飛ばす（数・楕円の半径 m・1 つの半径 m・押す秒）。字の形の煙が外へ
// はじけ、域の縁の吸い込みで消える。
constexpr int kBlastCount = 10;
constexpr float kBlastRadiusX = 2.8f;
constexpr float kBlastRadiusY = 1.0f;
constexpr float kBlastReach = 2.6f;
constexpr float kBlastSeconds = 0.1f;
// 叩きつけからこの秒の後、域全体の吸い込み（input.release）を入れ、はじけた輪を字の周りの箱の外に残さない。
constexpr float kRingFadeFrom = 0.3f;
// 叩きつけの白い光の秒。
constexpr float kFlashSeconds = 0.22f;
// 揺れ（F・Hz）と、手柄の振動（低い・高いモーター・F）。
constexpr int kShakeFrames = 36;
constexpr float kShakeFrequency = 20.0f;
constexpr float kRumbleLow = 1.0f;
constexpr float kRumbleHigh = 0.8f;
constexpr int kRumbleFrames = 30;
// 叩きつけの止め：字に固まった霧を、この F の間ほぼ止める（時間の倍率）。
constexpr int kHitStopFrames = 8;
constexpr float kHitStopScale = 0.05f;
// カメラが止まるまでの時定数 (秒)。
constexpr float kSettleSeconds = 0.18f;
// 速度を測る 1 フレームの最短 (秒)。速すぎる値（切り替わり）は捨てる (m/s)。
constexpr float kMinimumDt = 1.0f / 240.0f;
constexpr float kMaximumCameraSpeed = 60.0f;
constexpr float kFallbackFov = 0.87f;
// 上へ向ける時の、見上げの上限（ラジアン。真上を向いて向きが決まらなくならないように）。
constexpr float kMaximumPitch = 1.3f;
constexpr float kFallbackAspect = 16.0f / 9.0f;

constexpr uint64_t kShakeSource = 0x5444324855440011ull;
constexpr uint64_t kImpactSource = 0x5444324855440012ull;
constexpr uint64_t kFlashSource = 0x5444324855440014ull;
constexpr uint64_t kStreamBase = 0x5444324855440100ull;
constexpr uint64_t kBlastBase = 0x5444324855440200ull;
constexpr uint64_t kHitStopSource = 0x5444324855440015ull;
constexpr uint64_t kStillBlurSource = 0x5444324855440016ull;
constexpr int32_t kShakePriority = 340;
// 動きのぼかしを止める頼みの優先度（締めの演出のレンズ・ボスの演出のぼかしより上）。
constexpr int32_t kStillBlurPriority = 345;
// 全画面の効果（Action Post）は優先度の一番高い 1 つだけが掛かる：ボスの登場の効果（BossImpactMono）より上に置く。
constexpr int32_t kImpactPriority = 60;
constexpr int32_t kFlashOrder = 0;

float Hash(float seed) {
    const float x = std::sin(seed * 12.9898f) * 43758.547f;
    return x - std::floor(x);
}

Vec3 Normalized(Vec3 v, Vec3 fallback) { return VectorMath::Normalize(v, fallback); }

Player* FirstPlayer() {
    Player* found = nullptr;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView, Player& player) {
        if (found == nullptr)
            found = &player;
    });
    return found;
}

// 描画カメラを覚える（勝つ前の動きを、勝った時に続けて止めるため）。
void Record(FightEndSmokeState& st, const HIKARI::GameProjectCameraPose& rendered, float dt) {
    if (st.seen) {
        st.before = st.last;
        st.seenBefore = true;
    }
    st.last = rendered;
    st.lastDt = dt;
    st.seen = true;
}

Vec3 Velocity(Vec3 now, Vec3 before, float dt) {
    const Vec3 v = Scale(Difference(now, before), 1.0f / std::max(dt, kMinimumDt));
    return VectorMath::Length(v) > kMaximumCameraSpeed ? Vec3{} : v;
}

// 起点を今の描画カメラにして、その動きを時定数ぶん進めて止める。
void Rebase(FightEndSmokeState& st) {
    st.base = st.last;
    st.drift = {};
    st.targetDrift = {};
    if (st.seenBefore && st.lastDt > 0.0f) {
        st.drift = Scale(Velocity(st.last.eye, st.before.eye, st.lastDt), kSettleSeconds);
        st.targetDrift = Scale(Velocity(st.last.target, st.before.target, st.lastDt), kSettleSeconds);
    }
    st.holdSeconds = 0.0f;
}

HIKARI::GameProjectCameraPose Drifted(const FightEndSmokeState& st, float k) {
    HIKARI::GameProjectCameraPose pose = st.base;
    pose.eye = Add(pose.eye, Scale(st.drift, k));
    pose.target = Add(pose.target, Scale(st.targetDrift, k));
    if (st.lookUpRadians > 0.0f) {
        // 見上げを足す（水平の向きは変えない）。
        const Vec3 view = Difference(pose.target, pose.eye);
        const float length = VectorMath::Length(view);
        const Vec3 forward = Normalized(view, {0.0f, 0.0f, 1.0f});
        const Vec3 flat = Normalized({forward.x, 0.0f, forward.z}, {0.0f, 0.0f, 1.0f});
        const float pitch =
            std::min(std::asin(std::clamp(forward.y, -1.0f, 1.0f)) + st.lookUpRadians * k, kMaximumPitch);
        const Vec3 turned = Add(Scale(flat, std::cos(pitch)), Scale(Vec3{0.0f, 1.0f, 0.0f}, std::sin(pitch)));
        pose.target = Add(pose.eye, Scale(turned, std::max(length, 1.0f)));
    }
    return pose;
}

HIKARI::GameProjectCameraPose Toward(const HIKARI::GameProjectCameraPose& from, const HIKARI::GameProjectCameraPose& to,
                                     float k) {
    HIKARI::GameProjectCameraPose pose = to;
    pose.eye = VectorMath::Lerp(from.eye, to.eye, k);
    pose.target = VectorMath::Lerp(from.target, to.target, k);
    pose.up = Normalized(VectorMath::Lerp(from.up, to.up, k), to.up);
    pose.verticalFovRadians = VectorMath::Lerp(from.verticalFovRadians, to.verticalFovRadians, k);
    return pose;
}

// いま画を出しているのが、ほかのカメラ（演出の資産のカメラなど）か。出した姿勢と描画の姿勢の差では決めない
// （プレイヤーのカメラにも揺れなどの上乗せがあり、それを起点に取り直すと、上乗せが毎フレーム積もって流れていく）。
bool OtherCameraRenders(HIKARI::WorldView& world, uint64_t cameraHandle) {
    HIKARI::GameProjectCameraLens lens{};
    if (!world.GetCamera().GetControlLens(lens))
        return false;
    return lens.sourceCameraObjectHandle != 0 && lens.sourceCameraObjectHandle != cameraHandle;
}

// カメラを止める：勝った時の動きを続けて止め、霧を置いたら止まりきった姿勢へ寄せる。姿勢はプレイヤーのカメラへ
// 演出の頼み（重み 0）として渡す（決着の画面の LateUpdate は、プレイヤーのカメラが頼みを読む前に回り、ボスの演出の
// 渡しより後に書くので、こちらが勝つ）。
void HoldCamera(HIKARI::WorldView& world, FightEndSmokeState& st, Player* player, uint64_t cameraHandle,
                float lookUpDegrees, float dt) {
    HIKARI::GameProjectCameraPose rendered{};
    const bool read = world.GetCamera().GetRenderedPose(rendered);
    if (!st.holding) {
        if (!read && !st.seen)
            return;
        if (read)
            Record(st, rendered, dt);
        Rebase(st);
        st.lookUpRadians = std::max(lookUpDegrees, 0.0f) * VectorMath::kPi / 180.0f;
        st.holding = true;
    } else if (!st.restFrozen && read && OtherCameraRenders(world, cameraHandle)) {
        // まだ演出のカメラが描いている：その動きを起点に取り直す。
        Record(st, rendered, dt);
        Rebase(st);
    }
    HIKARI::GameProjectCameraPose pose{};
    if (st.restFrozen) {
        const HIKARI::GameProjectCameraPose from = st.submittedValid ? st.submitted : st.rest;
        pose = Toward(from, st.rest, 1.0f - std::exp(-dt / kSettleSeconds));
    } else {
        pose = Drifted(st, 1.0f - std::exp(-st.holdSeconds / kSettleSeconds));
    }
    st.holdSeconds += dt;
    st.submitted = pose;
    st.submittedValid = player != nullptr;
    if (player == nullptr)
        return;
    PlayerCinematicRequest request;
    request.eye = pose.eye;
    request.target = pose.target;
    request.fovRadians = pose.verticalFovRadians > 0.01f ? pose.verticalFovRadians : kFallbackFov;
    request.gameWeight = 0.0f;
    request.focus = pose.target;
    PlayerRules::RequestCinematic(*player, request);
}

// 画面の右がカメラの右（前 × 上）の向きか（写せなければ前 × 上の向きとみなす）と、描いた画の縦横比。
float ScreenRightSign(HIKARI::WorldView& world, Vec3 eye, Vec3 forward, Vec3 right, float& aspect) {
    HIKARI::GameProjectCameraViewSnapshot snapshot{};
    HIKARI::GameProjectWorldToScreenResult center{};
    HIKARI::GameProjectWorldToScreenResult side{};
    const Vec3 ahead = Add(eye, Scale(forward, 10.0f));
    if (!world.GetCamera().TryGetViewSnapshot(snapshot))
        return 1.0f;
    if (snapshot.aspectRatio > 0.1f)
        aspect = snapshot.aspectRatio;
    if (!HIKARI::ProjectWorldToScreen(snapshot, ahead, HIKARI::GameProjectScreenCoordinateSpace::PhysicalOutputPixels,
                                      center) ||
        !HIKARI::ProjectWorldToScreen(snapshot, Add(ahead, right),
                                      HIKARI::GameProjectScreenCoordinateSpace::PhysicalOutputPixels, side))
        return 1.0f;
    return side.x >= center.x ? 1.0f : -1.0f;
}

// 止まりきったカメラから見て、霧の字が絵の字の枠に重なる所へ、霧の域を置く。
bool Place(HIKARI::WorldView& world, FightEndSmokeState& st, const FightEndScreen& screen) {
    const HIKARI::GameProjectCameraPose& pose = st.rest;
    const Vec3 forward = Normalized(Difference(pose.target, pose.eye), {0.0f, 0.0f, 1.0f});
    Vec3 up = Difference(pose.up, Scale(forward, VectorMath::Dot(pose.up, forward)));
    up = Normalized(up, {0.0f, 1.0f, 0.0f});
    Vec3 right = Normalized(VectorMath::Cross(forward, up), {1.0f, 0.0f, 0.0f});
    float aspect = pose.aspectRatio > 0.1f ? pose.aspectRatio : kFallbackAspect;
    const float sign = ScreenRightSign(world, pose.eye, forward, right, aspect);
    right = Scale(right, sign);
    const float fov = pose.verticalFovRadians > 0.01f ? pose.verticalFovRadians : kFallbackFov;
    const float tanV = std::tan(fov * 0.5f);
    const float tanH = tanV * aspect;
    const float share = std::max(screen.winWordWidth / UiLayout::kReferenceWidth, 0.05f);
    const float distance = kModelWidth / (2.0f * share * tanH);
    const float nx = (screen.winWordX + screen.winWordWidth * 0.5f) / UiLayout::kReferenceWidth * 2.0f - 1.0f;
    const float ny = 1.0f - (screen.winWordY + screen.winWordHeight * 0.5f) / UiLayout::kReferenceHeight * 2.0f;
    st.center = Add(Add(Add(pose.eye, Scale(forward, distance)), Scale(right, nx * distance * tanH)),
                    Scale(up, ny * distance * tanV));
    st.right = right;
    st.up = up;
    st.back = VectorMath::Cross(right, up);
    GameLog::InfoBounded<384>("WinWord",
                              "place center=(%.3f,%.3f,%.3f) distance=%.3f fov=%.4f aspect=%.4f right=(%.3f,%.3f,%.3f) "
                              "sign=%.0f back=(%.3f,%.3f,%.3f)",
                              st.center.x, st.center.y, st.center.z, distance, fov, aspect, right.x, right.y, right.z,
                              sign, st.back.x, st.back.y, st.back.z);
    return true;
}

Vec3 Local(const FightEndSmokeState& st, float x, float y, float z) {
    return Add(Add(Add(st.center, Scale(st.right, x)), Scale(st.up, y)), Scale(st.back, z));
}

// 集まる筋の 1 本の、進み progress（集める間の 0〜1）の所。字の局所（x 右・y 上・z 手前、m）。u は筋の進み、own は
// 出だしの遅れを引いた進み。
struct StreamPoint {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float u = 0.0f;
    float own = 0.0f;
};

StreamPoint StreamAt(int k, float spin, float progress) {
    StreamPoint point{};
    const float seed = static_cast<float>(k) + 1.0f;
    const float delay = kStreamStagger * Hash(seed * 11.3f);
    point.own = VectorMath::Clamp01((progress - delay) / (1.0f - delay));
    point.u = std::pow(point.own, kStreamEase);
    const float angle = static_cast<float>(k) * VectorMath::kGoldenAngle + Hash(seed) * 0.6f;
    const float depth = kStartDepthMin + (kStartDepthMax - kStartDepthMin) * Hash(seed * 3.1f);
    const float startX = std::cos(angle) * kStartRadiusX;
    const float startY = std::sin(angle) * kStartRadiusY;
    const float targetX = (Hash(seed * 5.3f) * 2.0f - 1.0f) * kTargetSpreadX;
    const float targetY = (Hash(seed * 7.7f) * 2.0f - 1.0f) * kTargetSpreadY;
    // 行き先から出どころへの差を、進むほど回して縮める。
    const float turn = VectorMath::kTau * spin * point.u * (k % 2 == 0 ? 1.0f : -1.0f);
    const float dx = startX - targetX;
    const float dy = startY - targetY;
    const float shrink = 1.0f - point.u;
    point.x = targetX + (dx * std::cos(turn) - dy * std::sin(turn)) * shrink;
    point.y = targetY + (dx * std::sin(turn) + dy * std::cos(turn)) * shrink;
    // 進む向きに直角へ、細かく揺らす（まっすぐな管に見せない）。着くほど小さく。
    const float length = std::max(std::sqrt(dx * dx + dy * dy), 1.0e-3f);
    const float waver =
        kStreamWaver * shrink * std::sin(VectorMath::kTau * (kStreamWaverTurns * point.u + Hash(seed * 13.7f)));
    point.x += -dy / length * waver;
    point.y += dx / length * waver;
    point.z = depth * shrink;
    return point;
}

// 集まる筋：字の周りの楕円から、渦を巻いて字の中の点へ、加速しながら飛び込む。出した煙に筋の速さを持たせて、
// 置いた所に止まった線（墨の線）にせず、筋と一緒に字へ流れ込ませる（字の周りの箱で吸われて消える）。
void SendStreams(HIKARI::WorldView& world, HIKARI::ObjectView object, const FightEndScreen& screen,
                 const FightEndSmokeState& st, float progress) {
    if (!(screen.winStreamStrength > 0.0f))
        return;
    const float gatherSeconds = std::max(screen.winGatherSeconds, 0.05f);
    const float step = kStreamVelocityStep / gatherSeconds;
    bool accepted = true;
    for (int k = 0; k < kStreamCount; ++k) {
        const StreamPoint now = StreamAt(k, screen.winStreamSpin, progress);
        if (!(now.own > 0.0f) || now.u >= kStreamStop)
            continue;
        const StreamPoint before = StreamAt(k, screen.winStreamSpin, std::max(progress - step, 0.0f));
        const float scale = kStreamCarry / kStreamVelocityStep;
        HIKARI::GameProjectFluidInteraction emit{};
        emit.kind = HIKARI::GameProjectFluidInteractionKind::Emit;
        emit.position = Local(st, now.x, now.y, now.z);
        const Vec3 velocity =
            Add(Add(Scale(st.right, (now.x - before.x) * scale), Scale(st.up, (now.y - before.y) * scale)),
                Scale(st.back, (now.z - before.z) * scale));
        emit.direction = {velocity.x, velocity.y, velocity.z};
        emit.extents = {kStreamRadius, kStreamHeat, 0.0f};
        // 出始めはゆっくり濃くして、尾の細い筋から始める（いきなり丸い団子を出さない）。字の箱へ入る頃から細くして、
        // 箱の中では出さない（字の形の外に溜めない）。
        const float weight =
            VectorMath::Smoothstep(now.own / kStreamFadeIn) *
            (1.0f - VectorMath::Smoothstep((now.u - kStreamFadeFrom) / (kStreamStop - kStreamFadeFrom)));
        emit.strength = screen.winStreamStrength * weight;
        emit.channels = kWordChannel;
        FluidSubmit::Send(world, object.GetHandle(), kStreamBase + static_cast<uint64_t>(k), emit, accepted);
    }
}

// 叩きつけの瞬間：字の周りの残りの煙を外へ吹き飛ばす。
void SendBlast(HIKARI::WorldView& world, HIKARI::ObjectView object, const FightEndScreen& screen,
               const FightEndSmokeState& st) {
    bool accepted = true;
    for (int k = 0; k < kBlastCount; ++k) {
        const float angle = VectorMath::kTau * static_cast<float>(k) / static_cast<float>(kBlastCount);
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        const Vec3 at = Local(st, c * kBlastRadiusX, s * kBlastRadiusY, 0.0f);
        const Vec3 outward = Normalized(Add(Scale(st.right, c), Scale(st.up, s)), st.right);
        const auto push = FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Impulse, at, kBlastReach, outward,
                                            screen.winBlastSpeed, kWordChannel);
        FluidSubmit::Send(world, object.GetHandle(), kBlastBase + static_cast<uint64_t>(k), push, accepted);
    }
}

void Flash(HIKARI::WorldView& world, HIKARI::Color3 color, float alpha) {
    if (!(alpha > 0.002f))
        return;
    HIKARI::GameProjectUiSpriteRequest request{};
    request.sourceId = kFlashSource;
    request.order = kFlashOrder;
    request.flags = HIKARI::kGameProjectUiFillViewport;
    request.width = UiLayout::kReferenceWidth;
    request.height = UiLayout::kReferenceHeight;
    request.tint = {color.r, color.g, color.b, std::min(alpha, 1.0f)};
    (void)world.GetUi().SubmitSprite(UiLayout::kSolidTexture, request);
}

// 叩きつけの後の画：白い光と、全画面の効果（初めの数 F の白黒の閃き：前半は反転。字の真ん中から広がる衝撃の輪）。
void SlamImage(HIKARI::WorldView& world, const FightEndScreen& screen, float age) {
    const float flash = 1.0f - age / kFlashSeconds;
    if (flash > 0.0f)
        Flash(world, screen.winCoverColor, screen.winFlash * flash * flash);
    if (!screen.winImpactProfile.IsSet())
        return;
    const float monoSeconds = static_cast<float>(std::max(screen.winMonoFrames, 0)) / Feedback::kFramesPerSecond;
    const float mono = age < monoSeconds ? 1.0f : 0.0f;
    const float invert = age < monoSeconds * 0.5f ? 1.0f : 0.0f;
    const float k = age / std::max(screen.winShockSeconds, 0.05f);
    const float shock = k < 1.0f ? VectorMath::Clamp01(screen.winShock) * (1.0f - k) * (1.0f - k) : 0.0f;
    if (mono <= 0.0f && shock <= 0.0f)
        return;
    const float eased = 1.0f - (1.0f - std::min(k, 1.0f)) * (1.0f - std::min(k, 1.0f));
    HIKARI::GameProjectActionPostFrameRequest request{};
    request.sourceId = kImpactSource;
    request.priority = kImpactPriority;
    request.values[0] = {mono, invert, 0.0f, 0.0f};
    request.channelMasks[0] = 3u;
    request.values[2] = {shock, screen.winShockRadius * eased,
                         (screen.winWordX + screen.winWordWidth * 0.5f) / UiLayout::kReferenceWidth,
                         (screen.winWordY + screen.winWordHeight * 0.5f) / UiLayout::kReferenceHeight};
    request.channelMasks[2] = 15u;
    request.values[3] = {0.0f, 0.0f, 0.0f, 0.0f};
    request.channelMasks[3] = 3u;
    (void)world.GetPresentationVfx().SubmitActionPostProfile(std::string_view(screen.winImpactProfile.guid), request);
}

void Slam(HIKARI::WorldView& world, const FightEndScreen& screen, FightEndSmokeState& st, float time) {
    st.slammed = true;
    Feedback::CameraShakeParams shake{};
    shake.sourceId = kShakeSource;
    shake.priority = kShakePriority;
    shake.frames = kShakeFrames;
    shake.amplitude = screen.winShakeMeters;
    shake.frequency = kShakeFrequency;
    // 画角を一瞬狭めて（寄って）戻す：霧の字が、絵の字と一緒に大きい所から落ち着く。
    shake.fovDegrees = -screen.winPunchDegrees;
    Feedback::StartCameraShake(st.shake, shake);
    (void)Feedback::Rumble(world, kRumbleLow, kRumbleHigh, kRumbleFrames);
    (void)Feedback::RequestHitStop(world, kHitStopSource, Feedback::kBreakPriority, kHitStopFrames, kHitStopScale);
    GameLog::InfoBounded<192>("WinWord", "slam time=%.3f placed=%d", time, st.placed ? 1 : 0);
}

void Clear(HIKARI::WorldView& world, FightEndSmokeState& st) {
    if (st.smoke.IsValid())
        (void)world.GetVfx().Stop(st.smoke);
    const bool seen = st.seen;
    const bool seenBefore = st.seenBefore;
    const HIKARI::GameProjectCameraPose last = st.last;
    const HIKARI::GameProjectCameraPose before = st.before;
    const float lastDt = st.lastDt;
    st = {};
    st.seen = seen;
    st.seenBefore = seenBefore;
    st.last = last;
    st.before = before;
    st.lastDt = lastDt;
}

} // namespace

float SlamSeconds(const FightEndScreen& screen) {
    if (!screen.winSmokeEffect.IsSet())
        return -1.0f;
    // 霧を置いた時から数える（置けない時は、置くはずの時刻から）。
    const FightEndSmokeState& st = screen.smoke;
    const float start = st.placed ? st.placedSeconds : screen.winSmokeStartSeconds;
    return start + kSourceDelay + std::max(screen.winGatherSeconds, 0.0f);
}

void Step(HIKARI::WorldView& world, HIKARI::ObjectView object, FightEndScreen& screen, float time, float dt,
          bool coverStarted) {
    if (!screen.winSmokeEffect.IsSet())
        return;
    FightEndSmokeState& st = screen.smoke;
    Player* player = FirstPlayer();
    const HIKARI::Entity camera = player != nullptr ? player->camera : HIKARI::Entity{};
    HoldCamera(world, st, player, FeedbackCamera::Resolve(world, camera), screen.winLookUpDegrees, dt);
    // カメラを止めている間は、動きのぼかしを止める（締めの演出の後も舞台の雲は流れ続け、エンジンのぼかしが霧の字まで
    // 雲と同じ向きに引き伸ばす）。
    if (st.holding)
        (void)Feedback::SubmitMotionBlur(world, kStillBlurSource, kStillBlurPriority, 1.0f, 0.0f, 0.0f);

    if (!st.placed && time >= screen.winSmokeStartSeconds && st.holding) {
        if (!st.restFrozen) {
            st.rest = Drifted(st, 1.0f);
            st.restFrozen = true;
        }
        st.placed = Place(world, st, screen);
        st.placedSeconds = time;
    }
    const float slam = SlamSeconds(screen);
    if (st.placed) {
        const float gather = time - (st.placedSeconds + kSourceDelay);
        bool snap = false;
        bool clear = false;
        bool fade = false;
        bool release = coverStarted;
        float fill = 0.0f;
        if (!st.slammed && time >= slam)
            Slam(world, screen, st, time);
        if (!st.slammed) {
            const float progress = VectorMath::Clamp01(gather / std::max(screen.winGatherSeconds, 0.05f));
            if (gather >= 0.0f) {
                SendStreams(world, object, screen, st, progress);
                snap = progress >= kSnapFrom;
                fill = kFillGather * VectorMath::Smoothstep((progress - kFillGatherFrom) / (1.0f - kFillGatherFrom));
                clear = progress >= kClearFrom;
                // 集める間も域の煙を薄くしていく：筋は頭と短い尾だけが見え、通った跡を線として残さない。
                fade = true;
            }
        } else {
            const float age = time - slam;
            clear = true;
            fade = true;
            fill = kFillHold * (1.0f - VectorMath::Smoothstep(age / kFillHoldSeconds));
            if (age < kBlastSeconds)
                SendBlast(world, object, screen, st);
            release = release || age >= kRingFadeFrom;
        }
        if (coverStarted)
            fill = 0.0f;
        HIKARI::GameProjectVfxParameterOverrides parameters{};
        VfxParameters::SetBool(parameters, "input.snap", snap);
        VfxParameters::SetBool(parameters, "input.clear", clear);
        VfxParameters::SetBool(parameters, "input.fade", fade);
        VfxParameters::SetFloat(parameters, "input.fill", fill);
        VfxParameters::SetBool(parameters, "input.release", release);
        HIKARI::GameProjectTransform transform{};
        transform.position = st.center;
        transform.rotation = VectorMath::RotationFromAxes(st.right, st.up, st.back);
        transform.scale = {1.0f, 1.0f, 1.0f};
        const bool first = !st.smoke.IsValid();
        const bool played = VfxPlayback::PlayOrUpdate(world, st.smoke, screen.winSmokeEffect, transform, parameters);
        if (first)
            GameLog::InfoBounded<160>("WinWord", "play ok=%d valid=%d", played ? 1 : 0, st.smoke.IsValid() ? 1 : 0);
    } else if (!st.slammed && slam >= 0.0f && time >= slam) {
        // 霧を置けなかった（カメラが読めない）時も、手応えだけは出す。
        Slam(world, screen, st, time);
    }
    if (st.slammed) {
        SlamImage(world, screen, time - slam);
        (void)Feedback::SubmitCameraShake(world, st.shake, camera, dt);
    }
    if (screen.traceEveryFrames > 0 && st.traceFrames++ % screen.traceEveryFrames == 0) {
        HIKARI::GameProjectCameraPose rendered{};
        const bool read = world.GetCamera().GetRenderedPose(rendered);
        HIKARI::GameProjectCameraLens lens{};
        const bool lensRead = world.GetCamera().GetControlLens(lens);
        GameLog::InfoBounded<512>(
            "WinWord",
            "trace time=%.3f read=%d eye=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f) sent=%d eye=(%.2f,%.2f,%.2f) "
            "target=(%.2f,%.2f,%.2f) frozen=%d lens=%d source=%llu mine=%llu",
            time, read ? 1 : 0, rendered.eye.x, rendered.eye.y, rendered.eye.z, rendered.target.x, rendered.target.y,
            rendered.target.z, st.submittedValid ? 1 : 0, st.submitted.eye.x, st.submitted.eye.y, st.submitted.eye.z,
            st.submitted.target.x, st.submitted.target.y, st.submitted.target.z, st.restFrozen ? 1 : 0,
            lensRead ? 1 : 0, static_cast<unsigned long long>(lensRead ? lens.sourceCameraObjectHandle : 0),
            static_cast<unsigned long long>(FeedbackCamera::Resolve(world, camera)));
    }
}

void Watch(HIKARI::WorldView& world, FightEndScreen& screen, float dt) {
    FightEndSmokeState& st = screen.smoke;
    if (st.holding || st.placed || st.slammed || st.smoke.IsValid())
        Clear(world, st);
    HIKARI::GameProjectCameraPose rendered{};
    if (world.GetCamera().GetRenderedPose(rendered))
        Record(st, rendered, dt);
}

} // namespace Project_TD2_2::FightEndSmoke
