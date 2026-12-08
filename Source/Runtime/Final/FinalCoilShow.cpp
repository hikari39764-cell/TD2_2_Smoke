#include "FinalCoilShow.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "../BossBody/BossCinematicFx.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Player/PlayerRules.h"
#include "SerpentArena.h"
#include "SerpentComponent.h"

namespace Project_TD2_2::FinalCoilShow {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Add;
using VectorMath::Clamp01;
using VectorMath::Difference;
using VectorMath::ExpFollow;
using VectorMath::kRadiansPerDegree;
using VectorMath::Lerp;
using VectorMath::Normalize;
using VectorMath::Scale;
using VectorMath::Smoothstep;

constexpr Vec3 kUp{0.0f, 1.0f, 0.0f};
// 止める tick（毎 tick 入れ直す）。
constexpr int kHoldTicks = 2;
// 戻しを渡し切ってからカットを閉じるまでの余り（秒。描画の時計が規則の時計より遅れても、重み 1 まで出す）。
constexpr float kReturnMargin = 0.15f;
// 3 カット目のカメラの下の地面を探す：頭と島の中心の高い方からこの上から、この長さだけ下へ。
constexpr float kProbeAbove = 40.0f;
constexpr float kProbeReach = 200.0f;
// 3 カット目のカメラの高さを決める地面の点の数と、頭までのうち調べる割合（手前のこの割合の間を等間隔に）。
constexpr int kSlamGroundSamples = 4;
constexpr float kSlamGroundReach = 0.5f;
// 2 カット目の見る点：螺旋を降り切る所の、地面に載った体の真ん中の高さ（プレイヤーの体の中心から。m）。
constexpr float kWrapLandLift = 2.0f;
// 1・2 カット目のカメラを、置く所の下の地面からこれだけは上に置く (m。起伏の上や土手の中に埋まらない)。
constexpr float kEyeClear = 1.2f;

Vec3 Flat(Vec3 v) { return {v.x, 0.0f, v.z}; }
// 水平の前の向きに対する、画面の右（PlayerSystem の入力と同じ向き）。
Vec3 RightOf(Vec3 forward) { return {-forward.z, 0.0f, forward.x}; }

FinalCoilShot ShotOf(SerpentArenaMove move) {
    switch (move) {
    case SerpentArenaMove::CoilRise: return FinalCoilShot::Rise;
    case SerpentArenaMove::CoilWrap: return FinalCoilShot::Wrap;
    case SerpentArenaMove::CoilSlam: return FinalCoilShot::Slam;
    default: return FinalCoilShot::Return;
    }
}

const char* ShotName(FinalCoilShot shot) {
    switch (shot) {
    case FinalCoilShot::None: return "None";
    case FinalCoilShot::Rise: return "Rise";
    case FinalCoilShot::Wrap: return "Wrap";
    case FinalCoilShot::Slam: return "Slam";
    case FinalCoilShot::Return: return "Return";
    }
    return "?";
}

// カットへ入る：カットの長さと、置く所（螺旋の中ほど・叩きつけの所）を覚える。serpent は無くてもよい（戻しだけ）。
void Enter(const FinalPhase& final, FinalCoilShowState& show, FinalCoilShot shot, const Serpent* serpent,
           uint64_t tick) {
    show.shot = shot;
    show.shotSeconds = 0.0f;
    show.shotLength = std::max(final.coilShowReturnSeconds, 0.05f);
    if (serpent != nullptr) {
        const SerpentArenaRuntime& arena = serpent->arena;
        show.direction = arena.direction >= 0 ? 1 : -1;
        switch (shot) {
        case FinalCoilShot::Rise: show.shotLength = std::max(serpent->coilRiseSeconds, 0.1f); break;
        case FinalCoilShot::Wrap: {
            show.shotLength = std::max(serpent->coilWrapSeconds, 0.1f);
            // 螺旋を降り切る所：輪の上の、降り始めの角から回り切った角の点。
            const float end = arena.coilAngle + static_cast<float>(show.direction) * arena.coilSweep;
            show.wrapLand = {serpent->arenaCenterX + std::cos(end) * serpent->coilRadius, show.center.y,
                             serpent->arenaCenterZ + std::sin(end) * serpent->coilRadius};
            break;
        }
        case FinalCoilShot::Slam:
            show.shotLength = std::max(serpent->coilSlamSeconds, 0.1f);
            show.slamHead = serpent->state.headPosition;
            show.roarAt = arena.coilRoarAt;
            break;
        default: break;
        }
    }
    GameLog::InfoBounded<200>("Final", "CoilShot tick=%llu shot=%s length=%.2f player=(%.2f,%.2f,%.2f)",
                              static_cast<unsigned long long>(tick), ShotName(shot),
                              static_cast<double>(show.shotLength), static_cast<double>(show.player.x),
                              static_cast<double>(show.player.y), static_cast<double>(show.player.z));
}

// 描く頭の所：大蛇の見た目（SerpentLookSystem の Blend）と同じ決まりで、前の tick の終わりと今の間を補う。
Vec3 DrawnHead(const Serpent& serpent, float alpha) {
    const SerpentState& now = serpent.state;
    if (!serpent.drawBetweenTicks || !serpent.drawnFromValid)
        return now.headPosition;
    const SerpentState& from = serpent.drawnFrom;
    if (from.mode != now.mode || from.mode == SerpentMode::Hidden ||
        VectorMath::Length(Difference(now.headPosition, from.headPosition)) > serpent.drawJumpMeters)
        return now.headPosition;
    return Lerp(from.headPosition, now.headPosition, Clamp01(alpha));
}

struct Pose {
    Vec3 eye{};
    Vec3 target{};
    float fovDegrees = 60.0f;
};

// 描く頭の真ん中（見えている頭。規則の頭＝首の付け根から、顔の向きへ出た所）。カメラが見るのはこちら。
Vec3 DrawnFace(const Serpent& serpent, float alpha) {
    return Add(DrawnHead(serpent, alpha), Difference(SerpentArena::FaceCenter(serpent), serpent.state.headPosition));
}

// 1 カット目のカメラの所：プレイヤー（anchor）の右肩の後ろ（s は前へ寄る進み 0〜1）。
Vec3 RiseEye(const FinalPhase& f, const FinalCoilShowState& show, Vec3 anchor, float s) {
    const Vec3 forward = show.axis;
    const float back = f.coilRiseBack - f.coilRisePush * s;
    return Add(Add(Add(anchor, Scale(kUp, f.coilRiseHeight)), Scale(forward, -back)),
               Scale(RightOf(forward), f.coilRiseSide));
}

// 2 カット目のカメラの所：プレイヤー（anchor）の、螺旋を降り切る所の逆の後ろ。頭は回る向きの手前の側から降りて来るので、
// 回る向きの先へずらし、プレイヤーを頭の来る側の端に置く。
Vec3 WrapEye(const FinalPhase& f, const FinalCoilShowState& show, Vec3 anchor) {
    const Vec3 toward = Normalize(Flat(Difference(show.wrapLand, anchor)), show.axis);
    const Vec3 side = Scale(RightOf(toward), static_cast<float>(show.direction));
    return Add(Add(Add(anchor, Scale(kUp, f.coilWrapHeight)), Scale(toward, -f.coilWrapBack)),
               Scale(side, f.coilWrapSide));
}

// 1 カット目：プレイヤーの肩越しに、天へ伸びる頭を見上げる（遅れて追うので、頭が画面の上へ抜けていく）。
Pose RisePose(const FinalPhase& f, FinalCoilShowState& show, Vec3 face, float u, float dt) {
    Pose pose;
    pose.eye = RiseEye(f, show, show.anchor, Smoothstep(u));
    pose.eye.y = std::max(pose.eye.y, show.riseFloor);
    show.aim = Lerp(show.aim, face, ExpFollow(dt, f.coilRiseAimSeconds));
    pose.target = show.aim;
    pose.fovDegrees = Lerp(f.coilRiseFov, f.coilRiseFovEnd, Smoothstep(u));
    return pose;
}

// 2 カット目の見る点：頭と、螺旋を降り切る所の間（頭は画面の上に寄り、降りるにつれて真ん中へ来る）。終わりへ向けて
// プレイヤーへ少し寄せ、叩きつける時に、手前のプレイヤーと奥の体を 1 つの画に入れる。
Vec3 WrapGoal(const FinalPhase& f, const FinalCoilShowState& show, Vec3 face, float s) {
    const Vec3 land = Add(show.wrapLand, Scale(kUp, kWrapLandLift));
    const Vec3 falling = Lerp(face, land, Clamp01(f.coilWrapLandShare));
    return Lerp(falling, show.anchor, Clamp01(f.coilWrapPlayerShare) * s);
}

// 2 カット目：プレイヤーの後ろの少し高い所から、空から螺旋で降りて来る頭を追って見下ろしていく（1 カット目で画面の
// 上へ抜けた頭が、画面の上から降りて来る）。画角を狭めながら追い、叩きつける時には、手前のプレイヤー越しに、輪へ
// 落ちる体を長いレンズで見る（人を手前に置いて、大きさを比べさせる）。
Pose WrapPose(const FinalPhase& f, FinalCoilShowState& show, Vec3 face, float u, float dt) {
    const float s = Smoothstep(u);
    Pose pose;
    pose.eye = WrapEye(f, show, show.anchor);
    pose.eye.y = std::max(pose.eye.y, show.wrapFloor);
    show.aim = Lerp(show.aim, WrapGoal(f, show, face, s), ExpFollow(dt, f.coilWrapAimSeconds));
    pose.target = show.aim;
    pose.fovDegrees = Lerp(f.coilWrapFov, f.coilWrapFovEnd, s);
    return pose;
}

// 3 カット目：輪の内の低い所から、輪に叩きつけた体を見て、気流で半歩押し下げられ、輪の内で首をもたげて吠える頭へ
// 振り上げる（地面の体を画面の下に残す）。
Pose SlamPose(const FinalPhase& f, FinalCoilShowState& show, Vec3 face, float u, float dt) {
    const Vec3 look = Normalize(Flat(Difference(show.slamHead, show.slamEye)), show.axis);
    const float push = VectorMath::EaseOut(Clamp01(show.drawClock / std::max(f.coilSlamPushSeconds, 0.02f)));
    Pose pose;
    pose.eye = Add(show.slamEye, Scale(look, -f.coilSlamPushBack * push));
    const Vec3 goal = Lerp(face, show.slamHead, Clamp01(f.coilSlamBodyShare));
    show.aim = Lerp(show.aim, goal, ExpFollow(dt, f.coilSlamAimSeconds));
    pose.target = show.aim;
    pose.fovDegrees = Lerp(f.coilSlamFov, f.coilSlamFovEnd, Smoothstep(u));
    return pose;
}

// カットの初めの見る点（カットの初めのフレームから構図が決まっているように、遅れの元を置き直す）。
Vec3 FirstAim(const FinalPhase& f, const FinalCoilShowState& show, Vec3 face) {
    if (show.shot == FinalCoilShot::Wrap)
        return WrapGoal(f, show, face, 0.0f);
    if (show.shot == FinalCoilShot::Slam)
        return show.slamHead;
    return face;
}

// 真下の地面の高さ（見つからなければ偽）。
bool GroundBelow(BossFrame& frame, float x, float z, float fromY, float& ground) {
    HIKARI::GameProjectPhysicsRaycastQuery query{};
    query.origin = {x, fromY + kProbeAbove, z};
    query.direction = {0.0f, -1.0f, 0.0f};
    query.maxDistance = kProbeReach;
    query.filter.includeTriggers = 0;
    query.filter.ignoredObjectHandle = frame.playerObject.value;
    HIKARI::GameProjectPhysicsHit hit{};
    if (!frame.world.GetPhysicsQueries().Raycast(query, hit) || !std::isfinite(hit.position.y))
        return false;
    ground = hit.position.y;
    return true;
}

// カメラを置く所（eye）の下の地面から kEyeClear 上の高さ（地面が見つからなければ、下限なし）。
float EyeFloor(BossFrame& frame, Vec3 eye) {
    float ground = 0.0f;
    return GroundBelow(frame, eye.x, eye.z, eye.y, ground) ? ground + kEyeClear : -1.0e30f;
}

// 3 カット目のカメラの所：叩きつける頭の所から輪の内へ coilSlamInside、頭が滑っていく向きへ coilSlamSide。高さは、
// カメラから頭へ向かう途中（手前の半分）の地面のいちばん高い所から coilSlamHeight（窪みに入って手前の草や土手で頭が
// 隠れないように。地面が見つからなければ島の中心の高さ）。
void PlaceSlamEye(BossFrame& frame, const FinalPhase& f, FinalCoilShowState& show) {
    const Vec3 head = show.slamHead;
    const Vec3 inward = Normalize(Flat(Difference(show.center, head)), Scale(show.axis, -1.0f));
    // 上から見て反時計回りの外周の向き（外向き (cos, sin) を角度で微分した向き）に、回る向きを掛ける。
    const Vec3 slide = Scale(Vec3{inward.z, 0.0f, -inward.x}, static_cast<float>(show.direction));
    Vec3 at = Add(Add(head, Scale(inward, f.coilSlamInside)), Scale(slide, f.coilSlamSide));
    const float fromY = std::max(head.y, show.center.y);
    float highest = -1.0e30f;
    int found = 0;
    for (int i = 0; i < kSlamGroundSamples; ++i) {
        const float t = kSlamGroundReach * static_cast<float>(i) / static_cast<float>(kSlamGroundSamples - 1);
        const Vec3 p = Lerp(at, head, t);
        float ground = 0.0f;
        if (GroundBelow(frame, p.x, p.z, fromY, ground)) {
            highest = std::max(highest, ground);
            ++found;
        }
    }
    at.y = (found > 0 ? highest : show.center.y) + f.coilSlamHeight;
    show.slamEye = at;
    GameLog::InfoBounded<200>("Final", "CoilSlamEye at=(%.2f,%.2f,%.2f) ground=%d head=(%.2f,%.2f,%.2f)",
                              static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z), found,
                              static_cast<double>(head.x), static_cast<double>(head.y), static_cast<double>(head.z));
}

} // namespace

bool Holding(const FinalPhase& final) {
    const FinalCoilShot shot = final.coilShow.shot;
    return shot == FinalCoilShot::Rise || shot == FinalCoilShot::Wrap || shot == FinalCoilShot::Slam;
}

void Step(BossFrame& frame, FinalPhase& final) {
    FinalCoilShowState& show = final.coilShow;
    const uint64_t tick = frame.boss.tick;
    if (frame.player != nullptr)
        show.player = frame.playerCenter;
    bool any = false;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        if (any)
            return;
        any = true;
        const SerpentArenaRuntime& arena = serpent.arena;
        // 巻き付く前へ戻った（戦いのやり直し）：また見せる。
        if (!arena.coilStarted && show.shot == FinalCoilShot::None)
            show.shown = false;
        const bool coiling = SerpentArena::Coiling(arena.move);
        if (coiling && !show.shown && final.coilShowEnabled && frame.player != nullptr) {
            show.shown = true;
            show.axis = Normalize(Flat(Difference(serpent.state.headPosition, show.player)), arena.coilAway);
            show.center = {serpent.arenaCenterX, show.player.y, serpent.arenaCenterZ};
            Enter(final, show, ShotOf(arena.move), &serpent, tick);
            show.riseFloor = EyeFloor(frame, RiseEye(final, show, show.player, 0.0f));
            show.wrapFloor = -1.0e30f;
            // 巻き付きに入る命中：止め・白黒の閃き・揺れ（止めの一撃より短く）。
            if (final.coilShowStopFrames > 0)
                BossCinematicFx::HitStop(frame.boss, final.coilShowStopFrames);
            if (final.coilShowMonoSeconds > 0.0f)
                BossCinematicFx::MonoFlash(frame.boss, 1.0f, final.coilShowMonoSeconds);
            if (final.coilShowShake > 0.0f)
                BossCinematicFx::Shake(frame.boss, final.coilShowShake);
            return;
        }
        if (show.shot == FinalCoilShot::None || show.shot == FinalCoilShot::Return)
            return;
        const FinalCoilShot now = coiling ? ShotOf(arena.move) : FinalCoilShot::Return;
        if (now == show.shot)
            return;
        Enter(final, show, now, &serpent, tick);
        if (now == FinalCoilShot::Wrap)
            show.wrapFloor = EyeFloor(frame, WrapEye(final, show, show.player));
        if (now == FinalCoilShot::Slam)
            PlaceSlamEye(frame, final, show);
    });
    // 大蛇がいなくなった：戻す。
    if (!any && Holding(final))
        Enter(final, show, FinalCoilShot::Return, nullptr, tick);
    if (show.shot != FinalCoilShot::None) {
        show.shotSeconds += frame.dt;
        if (show.shot == FinalCoilShot::Return &&
            show.shotSeconds >= std::max(final.coilShowReturnSeconds, 0.05f) + kReturnMargin) {
            show.shot = FinalCoilShot::None;
            GameLog::InfoBounded<200>("Final", "CoilShot tick=%llu shot=None", static_cast<unsigned long long>(tick));
        }
    }
    if (Holding(final) && frame.player != nullptr)
        PlayerRules::HoldForCinematic(*frame.player, kHoldTicks);
}

void Update(FinalPhase& final, Player& player, float dt, float alpha) {
    FinalCoilShowState& show = final.coilShow;
    if (show.shot == FinalCoilShot::None || final.state.beat != FinalBeat::Fight) {
        show.drawnShot = FinalCoilShot::None;
        show.lastValid = false;
        return;
    }
    // 見る頭：見えている頭の真ん中（大蛇がいなければ、吠えた所）。
    Vec3 head = show.roarAt;
    bool hasHead = false;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        if (hasHead)
            return;
        hasHead = true;
        head = DrawnFace(serpent, alpha);
    });
    dt = std::max(dt, 0.0f);
    if (show.shot != show.drawnShot) {
        show.drawnShot = show.shot;
        show.drawClock = 0.0f;
        if (show.shot != FinalCoilShot::Return) {
            show.anchor = show.player;
            show.aim = FirstAim(final, show, head);
        }
    } else {
        show.drawClock += dt;
    }
    PlayerCinematicRequest request;
    request.focus = head;
    if (show.shot == FinalCoilShot::Return) {
        if (!show.lastValid)
            return;
        const float u = Clamp01(show.drawClock / std::max(final.coilShowReturnSeconds, 0.05f));
        request.eye = show.lastEye;
        request.target = show.lastTarget;
        request.fovRadians = show.lastFov;
        request.gameWeight = VectorMath::Smootherstep(u);
        PlayerRules::RequestCinematic(player, request);
        return;
    }
    const float u = Clamp01(show.drawClock / std::max(show.shotLength, 0.05f));
    Pose pose;
    switch (show.shot) {
    case FinalCoilShot::Rise: pose = RisePose(final, show, head, u, dt); break;
    case FinalCoilShot::Wrap: pose = WrapPose(final, show, head, u, dt); break;
    default: pose = SlamPose(final, show, head, u, dt); break;
    }
    const bool first = !show.lastValid || show.drawClock <= 0.0f;
    show.lastValid = true;
    show.lastEye = pose.eye;
    show.lastTarget = pose.target;
    show.lastFov = std::clamp(pose.fovDegrees, 5.0f, 120.0f) * kRadiansPerDegree;
    request.eye = show.lastEye;
    request.target = show.lastTarget;
    request.fovRadians = show.lastFov;
    request.gameWeight = 0.0f;
    PlayerRules::RequestCinematic(player, request);
    if (first)
        GameLog::InfoBounded<200>("Final", "CoilCamera shot=%s eye=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f) fov=%.1f",
                                  ShotName(show.shot), static_cast<double>(pose.eye.x), static_cast<double>(pose.eye.y),
                                  static_cast<double>(pose.eye.z), static_cast<double>(pose.target.x),
                                  static_cast<double>(pose.target.y), static_cast<double>(pose.target.z),
                                  static_cast<double>(pose.fovDegrees));
}

} // namespace Project_TD2_2::FinalCoilShow
