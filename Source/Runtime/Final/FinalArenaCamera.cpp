#include "FinalArenaCamera.h"

#include <algorithm>
#include <cmath>

#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Player/PlayerRules.h"
#include "SerpentArena.h"
#include "SerpentGround.h"

namespace Project_TD2_2::FinalArenaCamera {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::kRadiansPerDegree;
using VectorMath::Lerp;

// 確かめの記録を書く間（tick）。Serpent.traceEveryFrames が 0 なら書かない。
constexpr float kTickSeconds = 1.0f / FixedTick::kPerSecond;

struct Tier {
    float distance, rise, lookUp, pitch, minPitch, pitchFollow, fov, deadZone, softZone, maxAngle;
};

Tier NearTier(const FinalPhase& f) {
    return {f.arenaCameraNearDistance, f.arenaCameraNearRise,       f.arenaCameraNearLookUp,
            f.arenaCameraNearPitch,    f.arenaCameraNearMinPitch,   f.arenaCameraNearPitchFollow,
            f.arenaCameraNearFov,      f.arenaCameraNearDeadZone,   f.arenaCameraNearSoftZone,
            f.arenaCameraNearMaxAngle};
}
Tier MidTier(const FinalPhase& f) {
    return {f.arenaCameraMidDistance, f.arenaCameraMidRise,     f.arenaCameraMidLookUp,   f.arenaCameraMidPitch,
            f.arenaCameraMidMinPitch, f.arenaCameraMidPitchFollow, f.arenaCameraMidFov, f.arenaCameraMidDeadZone,
            f.arenaCameraMidSoftZone, f.arenaCameraMidMaxAngle};
}
Tier FarTier(const FinalPhase& f) {
    return {f.arenaCameraFarDistance, f.arenaCameraFarRise,     f.arenaCameraFarLookUp,   f.arenaCameraFarPitch,
            f.arenaCameraFarMinPitch, f.arenaCameraFarPitchFollow, f.arenaCameraFarFov, f.arenaCameraFarDeadZone,
            f.arenaCameraFarSoftZone, f.arenaCameraFarMaxAngle};
}

// 画角 0（変えない）を混ぜる時は、相手の側の 0 でない値を使う（0 と混ぜると画角が狭まって見える）。
float MixFov(float a, float b, float t) {
    if (a <= 0.0f && b <= 0.0f)
        return 0.0f;
    if (a <= 0.0f)
        return t >= 0.5f ? b : 0.0f;
    if (b <= 0.0f)
        return t < 0.5f ? a : 0.0f;
    return Lerp(a, b, t);
}

Tier Mix(const Tier& a, const Tier& b, float t) {
    return {Lerp(a.distance, b.distance, t),     Lerp(a.rise, b.rise, t),
            Lerp(a.lookUp, b.lookUp, t),         Lerp(a.pitch, b.pitch, t),
            Lerp(a.minPitch, b.minPitch, t),     Lerp(a.pitchFollow, b.pitchFollow, t),
            MixFov(a.fov, b.fov, t),             Lerp(a.deadZone, b.deadZone, t),
            Lerp(a.softZone, b.softZone, t),     Lerp(a.maxAngle, b.maxAngle, t)};
}

// 境 edge の前後 blend m で 0 → 1。
float Across(float distance, float edge, float blend) {
    if (blend <= 0.0f)
        return distance >= edge ? 1.0f : 0.0f;
    return VectorMath::Smoothstep((distance - (edge - blend)) / (2.0f * blend));
}

void Clear(FinalArenaCameraState* state, Player& player) {
    if (player.giantLock.active)
        PlayerRules::SetGiantLock(player, PlayerGiantLock{});
    if (state != nullptr)
        *state = {};
}

} // namespace

void Step(const FinalPhase* final, FinalArenaCameraState* state, const Serpent* serpent, Player& player,
          uint64_t tick) {
    if (final == nullptr || state == nullptr || serpent == nullptr || !final->arenaCameraEnabled) {
        Clear(state, player);
        return;
    }
    const FinalPhase& f = *final;
    FinalArenaCameraState& s = *state;
    // 狙うのは、見えている頭の真ん中（頭の位置は首の付け根）。
    const Vec3 head = SerpentArena::FaceCenter(*serpent);
    const Vec3 pivot = player.cameraPivot;
    const float flat = std::hypot(head.x - pivot.x, head.z - pivot.z);
    const float elevation = std::atan2(head.y - pivot.y, std::max(flat, 0.01f)) / kRadiansPerDegree;

    // 段：近 → 中 → 遠。
    const float toMid = Across(flat, f.arenaCameraNearMeters, f.arenaCameraBlendMeters);
    const float toFar = Across(flat, std::max(f.arenaCameraFarMeters, f.arenaCameraNearMeters), f.arenaCameraBlendMeters);
    const Tier tier = Mix(Mix(NearTier(f), MidTier(f), toMid), FarTier(f), toFar);

    // 縁の下に隠れた（巻き付いた後は、輪のところで地面へ潜った）：最後に見えていた所を向いたまま、追わない。
    const float fromCenter = std::hypot(head.x - serpent->arenaCenterX, head.z - serpent->arenaCenterZ);
    const bool hidden = head.y < f.arenaCameraGround - f.arenaCameraHideBelow &&
                        (fromCenter > f.arenaCameraEdgeMeters || serpent->arena.coiled);
    const Vec3 aim{head.x, head.y + f.arenaCameraAimHeight, head.z};
    if (!hidden || !s.seen) {
        s.lastSeen = aim;
        s.seen = true;
    }
    // 真上：向きを止める。過ぎたら、しばらくゆっくり追い直す。
    const bool overhead = elevation > f.arenaCameraOverheadDegrees;
    if (s.overhead && !overhead)
        s.recoverLeft = f.arenaCameraRecoverSeconds;
    s.overhead = overhead;
    s.recoverLeft = std::max(0.0f, s.recoverLeft - kTickSeconds);

    PlayerGiantLock lock{};
    lock.active = true;
    lock.aimPoint = hidden ? s.lastSeen : aim;
    lock.distance = tier.distance;
    lock.rise = tier.rise;
    lock.lookUp = tier.lookUp;
    lock.pitch = tier.pitch;
    lock.minPitch = tier.minPitch;
    lock.pitchFollow = tier.pitchFollow;
    lock.fov = tier.fov;
    lock.deadZone = tier.deadZone;
    lock.deadZoneInner = 0.0f;
    lock.softZone = std::max(tier.softZone, tier.deadZone);
    lock.deadZoneMaxAngle = tier.maxAngle;
    lock.yawSeconds = f.arenaCameraYawSeconds;
    lock.yawMaxSpeed = f.arenaCameraYawMaxSpeed;
    if (s.recoverLeft > 0.0f) {
        lock.yawSeconds = std::max(lock.yawSeconds, f.arenaCameraRecoverSeconds);
        lock.yawMaxSpeed = std::min(lock.yawMaxSpeed, f.arenaCameraRecoverMaxSpeed);
    }
    lock.holdYaw = overhead || hidden;
    // 噛みつきの予備：少し引く。刺さってもがく間・引き抜く間は、すぐそばの頭が画面を覆わないよう、もっと引く。
    if (serpent->arena.move == SerpentArenaMove::BiteCoil || serpent->arena.move == SerpentArenaMove::BiteLunge)
        lock.distance += std::max(f.arenaCameraBitePullBack, 0.0f);
    else if (serpent->arena.move == SerpentArenaMove::BiteStuck || serpent->arena.move == SerpentArenaMove::BiteSlide)
        lock.distance += std::max(f.arenaCameraStuckPullBack, 0.0f);

    // 振り向け：技を出し始めた時、ロックしていなくて、頭が画面の外なら。
    const int attack = static_cast<int>(serpent->ground.attack);
    const int move = static_cast<int>(serpent->arena.move);
    const bool began = (attack != 0 && attack != s.lastAttack) ||
                       (serpent->arena.move == SerpentArenaMove::BiteApproach && move != s.lastMove);
    s.lastAttack = attack;
    s.lastMove = move;
    if (began && f.arenaCameraGlance && !player.lockedOn) {
        const float headYaw = std::atan2(head.x - pivot.x, head.z - pivot.z);
        const float off = std::abs(std::remainder(headYaw - player.cameraYaw, VectorMath::kTau)) / kRadiansPerDegree;
        if (off > f.arenaCameraGlanceOffscreen)
            s.glanceLeft = f.arenaCameraGlanceHold;
    }
    s.glanceLeft = std::max(0.0f, s.glanceLeft - kTickSeconds);
    lock.glancePoint = aim;
    lock.glance = s.glanceLeft > 0.0f ? 1.0f : 0.0f;
    lock.glanceDegrees = f.arenaCameraGlanceDegrees;
    lock.glanceSeconds = f.arenaCameraGlanceSeconds;
    PlayerRules::SetGiantLock(player, lock);
    s.active = true;

    if (serpent->traceEveryFrames > 0 && ++s.traceTick >= serpent->traceEveryFrames) {
        s.traceTick = 0;
        GameLog::InfoBounded<240>(
            "Serpent", "ArenaCamera tick=%llu flat=%.1f elevation=%.1f mid=%.2f far=%.2f distance=%.2f pitch=%.1f "
                       "minPitch=%.1f fov=%.1f hold=%d hidden=%d recover=%.2f glance=%.2f locked=%d yaw=%.1f",
            static_cast<unsigned long long>(tick), static_cast<double>(flat), static_cast<double>(elevation),
            static_cast<double>(toMid), static_cast<double>(toFar), static_cast<double>(lock.distance),
            static_cast<double>(lock.pitch), static_cast<double>(lock.minPitch), static_cast<double>(lock.fov),
            static_cast<int>(lock.holdYaw), static_cast<int>(hidden), static_cast<double>(s.recoverLeft),
            static_cast<double>(s.glanceLeft), static_cast<int>(player.lockedOn),
            static_cast<double>(player.cameraYaw / kRadiansPerDegree));
    }
}

} // namespace Project_TD2_2::FinalArenaCamera
