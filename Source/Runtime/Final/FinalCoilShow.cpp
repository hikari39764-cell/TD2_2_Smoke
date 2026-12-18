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
// 2 カット目のカメラが、終わりに地面へ近づく所を調べる点の数と間 (m)、そのいちばん高い所から上に置く高さ（丈の高い草に
// 埋まらない。m）。高さの下限に着く前から、この幅 (m) でなめらかに止める。
constexpr int kWrapGroundSamples = 7;
constexpr float kWrapGroundGap = 7.0f;
constexpr float kWrapClear = 8.0f;
constexpr float kFloorSoftness = 4.0f;
// 3 カット目：叩きつける前に、見る点を落ちてくる頭の方へ寄せる割合と、叩きつけた後に頭を追い始めるまでの秒。
constexpr float kSlamFallShare = 0.3f;
constexpr float kSlamFollowSeconds = 0.3f;
// 4 カット目のカメラを置いてよい、島の真ん中からの距離の上限 (m。島の縁の外へ出さない)。
constexpr float kRoarEyeRadius = 66.0f;
// プレイヤーが大蛇の頭の方へ向き直る速さ（度/秒）。
constexpr float kPlayerTurnDegrees = 240.0f;
// 1・2 カット目のカメラを、置く所の下の地面からこれだけは上に置く (m。起伏の上や土手の中に埋まらない)。
constexpr float kEyeClear = 1.2f;

Vec3 Flat(Vec3 v) { return {v.x, 0.0f, v.z}; }
// 水平の前の向きに対する、画面の右（PlayerSystem の入力と同じ向き）。
Vec3 RightOf(Vec3 forward) { return {-forward.z, 0.0f, forward.x}; }

// 大蛇のいまの動きのカット。伸び切る coilWrapEarlySeconds 前から 2 カット目、叩きつける coilSlamLeadSeconds 前から
// 3 カット目にする。
FinalCoilShot ShotOf(const FinalPhase& final, const Serpent& serpent) {
    switch (serpent.arena.move) {
    case SerpentArenaMove::CoilRise:
        return serpent.arena.moveSeconds >= serpent.coilRiseSeconds - final.coilWrapEarlySeconds ? FinalCoilShot::Wrap
                                                                                                 : FinalCoilShot::Rise;
    case SerpentArenaMove::CoilWrap:
        return serpent.arena.moveSeconds >= serpent.coilWrapSeconds - final.coilSlamLeadSeconds ? FinalCoilShot::Slam
                                                                                                : FinalCoilShot::Wrap;
    case SerpentArenaMove::CoilSlam:
        return serpent.arena.coilReared && serpent.arena.moveSeconds >= final.coilRoarCutSeconds ? FinalCoilShot::Roar
                                                                                                 : FinalCoilShot::Slam;
    default: return FinalCoilShot::Return;
    }
}

const char* ShotName(FinalCoilShot shot) {
    switch (shot) {
    case FinalCoilShot::None: return "None";
    case FinalCoilShot::Rise: return "Rise";
    case FinalCoilShot::Wrap: return "Wrap";
    case FinalCoilShot::Slam: return "Slam";
    case FinalCoilShot::Roar: return "Roar";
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
        case FinalCoilShot::Rise:
            show.shotLength = std::max(serpent->coilRiseSeconds - final.coilWrapEarlySeconds, 0.1f);
            break;
        case FinalCoilShot::Wrap:
            show.shotLength =
                std::max(final.coilWrapEarlySeconds + serpent->coilWrapSeconds - final.coilSlamLeadSeconds, 0.1f);
            break;
        case FinalCoilShot::Slam:
            show.shotLength = std::max(final.coilRoarCutSeconds + final.coilSlamLeadSeconds, 0.1f);
            show.slamHead = SerpentArena::CoilLanding(*serpent);
            show.roarAt = show.slamHead;
            break;
        case FinalCoilShot::Roar:
            show.shotLength = std::max(serpent->coilSlamSeconds - final.coilRoarCutSeconds, 0.1f);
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

// 描く頭（見えている頭の真ん中）と、頭の進む向き。大蛇の見た目（SerpentLookSystem の Blend）と同じ決まりで、前の tick の
// 終わりと今の間を補う。カメラが見るのは、規則の頭（首の付け根）ではなく、こちら。
struct DrawnHead {
    Vec3 face{};
    Vec3 forward{0.0f, 0.0f, 1.0f};
    // 額の向き（頭の上の向き）。
    Vec3 up{0.0f, 1.0f, 0.0f};
};

DrawnHead DrawnHeadOf(const Serpent& serpent, float alpha) {
    const SerpentState& now = serpent.state;
    const auto faceOf = [&serpent](const SerpentState& state) {
        return Add(state.headPosition,
                   Scale(Normalize(FaceForward(state), state.headForward), serpent.arenaFaceMeters));
    };
    DrawnHead drawn{faceOf(now), Normalize(now.headForward, Vec3{0.0f, 0.0f, 1.0f}), Normalize(FaceUp(now), kUp)};
    const SerpentState& from = serpent.drawnFrom;
    if (!serpent.drawBetweenTicks || !serpent.drawnFromValid || from.mode != now.mode ||
        from.mode == SerpentMode::Hidden ||
        VectorMath::Length(Difference(now.headPosition, from.headPosition)) > serpent.drawJumpMeters)
        return drawn;
    const float t = Clamp01(alpha);
    drawn.face = Lerp(faceOf(from), drawn.face, t);
    drawn.forward = Normalize(Lerp(from.headForward, now.headForward, t), drawn.forward);
    drawn.up = Normalize(Lerp(FaceUp(from), FaceUp(now), t), drawn.up);
    return drawn;
}

struct Pose {
    Vec3 eye{};
    Vec3 target{};
    float fovDegrees = 60.0f;
};

// 1 カット目のカメラの所：プレイヤー（anchor）の右肩の後ろ（s は前へ寄る進み 0〜1）。
Vec3 RiseEye(const FinalPhase& f, const FinalCoilShowState& show, Vec3 anchor, float s) {
    const Vec3 forward = show.axis;
    const float back = f.coilRiseBack - f.coilRisePush * s;
    return Add(Add(Add(anchor, Scale(kUp, f.coilRiseHeight)), Scale(forward, -back)),
               Scale(RightOf(forward), f.coilRiseSide));
}

// 2 カット目のカメラの所：見えている頭の前（進む向き heading の先。昇る間は頭の上）の、輪の内の側。昇っている間は、額
// brow の側（顎の側から見ると、燃える目が頭の上の 2 つの玉に見える）。u はカットの進み（0〜1）。
Vec3 WrapEye(const FinalPhase& f, const FinalCoilShowState& show, Vec3 face, Vec3 heading, Vec3 brow, float u) {
    const float s = Smoothstep(u);
    const Vec3 inward = Normalize(Flat(Difference(show.center, face)), Scale(show.axis, -1.0f));
    const Vec3 beside = Lerp(inward, brow, Smoothstep(heading.y));
    return Add(
        Add(Add(face, Scale(heading, Lerp(f.coilWrapAhead, f.coilWrapAheadEnd, s))), Scale(beside, f.coilWrapInside)),
        Scale(kUp, Lerp(f.coilWrapHeight, f.coilWrapHeightEnd, s)));
}

// 高さ y を、下限 floor より下げない（着く前からなめらかに止まる）。
float SoftFloor(float y, float floor) {
    if (floor < -1.0e6f)
        return y;
    const float d = y - floor;
    return floor + 0.5f * (d + std::sqrt(d * d + kFloorSoftness * kFloorSoftness));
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

// 2 カット目：頭の前を、輪の内の側から顔を振り返りながら一緒に飛ぶ。頭は画の外へ出ず、終わりへ向けて追い付いて、
// 画いっぱいに迫る。
Pose WrapPose(const FinalPhase& f, FinalCoilShowState& show, const DrawnHead& head, float u, float dt) {
    const float follow = ExpFollow(dt, f.coilWrapTurnSeconds);
    show.heading = Normalize(Lerp(show.heading, head.forward, follow), head.forward);
    show.brow = Normalize(Lerp(show.brow, head.up, follow), head.up);
    Pose pose;
    pose.eye = WrapEye(f, show, head.face, show.heading, show.brow, u);
    pose.eye.y = SoftFloor(pose.eye.y, show.wrapFloor);
    pose.target = Add(head.face, Scale(show.heading, f.coilWrapLead));
    pose.fovDegrees = Lerp(f.coilWrapFov, f.coilWrapFovEnd, Smoothstep(u));
    return pose;
}

// 3 カット目：輪の内の低い所から、上から飛び込んで来る頭が輪に叩きつけられるのを見て、気流で半歩押し下げられ、地を滑って
// 輪の内で首をもたげて吠える頭を追う（地面の体を画面の下に残す）。
Pose SlamPose(const FinalPhase& f, FinalCoilShowState& show, Vec3 face, float u, float dt) {
    const Vec3 look = Normalize(Flat(Difference(show.slamHead, show.slamEye)), show.axis);
    const float landed = show.drawClock - std::max(f.coilSlamLeadSeconds, 0.0f);
    const float push = VectorMath::EaseOut(Clamp01(landed / std::max(f.coilSlamPushSeconds, 0.02f)));
    Pose pose;
    pose.eye = Add(show.slamEye, Scale(look, -f.coilSlamPushBack * push));
    const Vec3 follow = Add(Lerp(face, show.slamHead, Clamp01(f.coilSlamBodyShare)), Scale(kUp, f.coilSlamAimLift));
    const Vec3 goal = Lerp(Lerp(show.slamHead, face, kSlamFallShare), follow, Smoothstep(landed / kSlamFollowSeconds));
    show.aim = Lerp(show.aim, goal, ExpFollow(dt, f.coilSlamAimSeconds));
    pose.target = show.aim;
    pose.fovDegrees = Lerp(f.coilSlamFov, f.coilSlamFovEnd, Smoothstep(u));
    return pose;
}

// 4 カット目：プレイヤーの後ろの離れた低い所から、長いレンズで、小さなプレイヤーの背の向こうに、大きく迫って吠える頭を見る。
Pose RoarPose(const FinalPhase& f, const FinalCoilShowState& show, Vec3 face, float u) {
    Pose pose;
    pose.eye = show.roarEye;
    const Vec3 toFace = Normalize(Difference(face, pose.eye), show.axis);
    const Vec3 toPlayer = Normalize(Difference(show.player, pose.eye), toFace);
    const Vec3 look = Normalize(Lerp(toPlayer, toFace, Clamp01(f.coilRoarHeadShare)), toFace);
    pose.target = Add(pose.eye, Scale(look, 20.0f));
    // 島の縁で下がれなかった分は、画角を広げて、プレイヤーの写る大きさを同じにする。
    const float fov = Lerp(f.coilRoarFov, f.coilRoarFovEnd, Smoothstep(u)) * kRadiansPerDegree;
    pose.fovDegrees =
        2.0f * std::atan(std::tan(0.5f * fov) * f.coilRoarBack / std::max(show.roarDistance, 1.0f)) / kRadiansPerDegree;
    return pose;
}

// カットの初めの見る点（カットの初めのフレームから構図が決まっているように、遅れの元を置き直す）。
Vec3 FirstAim(const FinalCoilShowState& show, Vec3 face) {
    return show.shot == FinalCoilShot::Slam ? Lerp(show.slamHead, face, kSlamFallShare) : face;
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

// 2 カット目のカメラの高さの下限：終わりにカメラが着く所（叩きつける所の先の、輪の内の側）から手前の、地面のいちばん
// 高い所から kWrapClear 上。
float WrapFloor(BossFrame& frame, const FinalPhase& f, const FinalCoilShowState& show) {
    const Vec3 out = Normalize(Flat(Difference(show.slamHead, show.center)), show.axis);
    const Vec3 along = Scale(Vec3{-out.z, 0.0f, out.x}, static_cast<float>(show.direction));
    float highest = -1.0e30f;
    for (int i = 0; i < kWrapGroundSamples; ++i) {
        // 終わりの所の少し先から、手前へ。
        const Vec3 at = Add(WrapEye(f, show, show.slamHead, along, kUp, 1.0f),
                            Scale(along, kWrapGroundGap * (1.0f - static_cast<float>(i))));
        float ground = 0.0f;
        if (GroundBelow(frame, at.x, at.z, at.y, ground))
            highest = std::max(highest, ground + kWrapClear);
    }
    return highest;
}

// 4 カット目のカメラの所：大蛇の逆の側へ、プレイヤーから coilRoarBack 離れた所（島の縁の外へは出ない）。
void PlaceRoarEye(BossFrame& frame, const FinalPhase& f, FinalCoilShowState& show) {
    const Vec3 toward = Normalize(Flat(Difference(show.roarAt, show.player)), show.axis);
    // プレイヤーから後ろへ下がって、島の真ん中から kRoarEyeRadius の円に当たるまでの距離。
    const Vec3 from = Flat(Difference(show.player, show.center));
    const float b = -VectorMath::Dot(from, toward);
    const float c = VectorMath::Dot(from, from) - kRoarEyeRadius * kRoarEyeRadius;
    const float room = -b + std::sqrt(std::max(b * b - c, 0.0f));
    show.roarDistance = std::clamp(std::max(f.coilRoarBack, 2.0f), 2.0f, std::max(room, 4.0f));
    const float share = show.roarDistance / std::max(f.coilRoarBack, 2.0f);
    Vec3 at = Add(Add(show.player, Scale(toward, -show.roarDistance)), Scale(RightOf(toward), f.coilRoarSide * share));
    float highest = -1.0e30f;
    for (int i = 0; i < kSlamGroundSamples; ++i) {
        const Vec3 p =
            Lerp(at, show.player, 0.85f * static_cast<float>(i) / static_cast<float>(kSlamGroundSamples - 1));
        float ground = 0.0f;
        if (GroundBelow(frame, p.x, p.z, show.center.y, ground))
            highest = std::max(highest, ground);
    }
    at.y = (highest > -1.0e29f ? highest : show.center.y) + f.coilRoarEyeHeight;
    show.roarEye = at;
}

// 大蛇の頭の方へ、プレイヤーを少しずつ向き直らせる（演出の間、プレイヤーは動けない）。
void FaceHead(BossFrame& frame, Vec3 head) {
    const Vec3 facing = PlayerRules::GetFacing(*frame.player);
    const Vec3 toward = Normalize(Flat(Difference(head, frame.playerCenter)), facing);
    PlayerRules::FaceDirection(*frame.player,
                               VectorMath::TurnAtMost(Normalize(Flat(facing), toward), toward,
                                                      kPlayerTurnDegrees * kRadiansPerDegree * frame.dt, 1e-4f));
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
    return shot != FinalCoilShot::None && shot != FinalCoilShot::Return;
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
            Enter(final, show, ShotOf(final, serpent), &serpent, tick);
            show.riseFloor = EyeFloor(frame, RiseEye(final, show, show.player, 0.0f));
            show.wrapFloor = -1.0e30f;
            show.wrapPlanned = false;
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
        if (coiling && frame.player != nullptr)
            FaceHead(frame, serpent.state.headPosition);
        if (arena.move == SerpentArenaMove::CoilWrap && !show.wrapPlanned) {
            show.wrapPlanned = true;
            show.slamHead = SerpentArena::CoilLanding(serpent);
            show.wrapFloor = WrapFloor(frame, final, show);
        }
        const FinalCoilShot now = coiling ? ShotOf(final, serpent) : FinalCoilShot::Return;
        if (now == show.shot)
            return;
        Enter(final, show, now, &serpent, tick);
        if (now == FinalCoilShot::Slam)
            PlaceSlamEye(frame, final, show);
        if (now == FinalCoilShot::Roar)
            PlaceRoarEye(frame, final, show);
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
    DrawnHead head{show.roarAt, show.heading, show.brow};
    bool hasHead = false;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        if (hasHead)
            return;
        hasHead = true;
        head = DrawnHeadOf(serpent, alpha);
    });
    dt = std::max(dt, 0.0f);
    if (show.shot != show.drawnShot) {
        show.drawnShot = show.shot;
        show.drawClock = 0.0f;
        if (show.shot != FinalCoilShot::Return) {
            show.anchor = show.player;
            show.aim = FirstAim(show, head.face);
            show.heading = head.forward;
            show.brow = head.up;
        }
    } else {
        show.drawClock += dt;
    }
    PlayerCinematicRequest request;
    request.focus = head.face;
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
    case FinalCoilShot::Rise: pose = RisePose(final, show, head.face, u, dt); break;
    case FinalCoilShot::Wrap: pose = WrapPose(final, show, head, u, dt); break;
    case FinalCoilShot::Roar: pose = RoarPose(final, show, head.face, u); break;
    default: pose = SlamPose(final, show, head.face, u, dt); break;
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
