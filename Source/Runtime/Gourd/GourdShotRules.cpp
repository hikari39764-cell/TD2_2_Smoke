#include "GourdShotRules.h"

#include <algorithm>
#include <cmath>

#include "../Common/VectorMath.h"

namespace Project_TD2_2 {

float GourdShotRules::GetFalloffFraction(const GourdShot& shot, float distance) {
    const float start = std::min(shot.falloffStart, shot.range);
    if (distance <= start)
        return 0.0f;
    return shot.range > start ? VectorMath::Clamp01((distance - start) / (shot.range - start)) : 1.0f;
}

float GourdShotRules::GetDamageAtDistance(const GourdShot& shot, float distance) {
    return shot.damage * (1.0f - (1.0f - shot.finalDamageRatio) * GetFalloffFraction(shot, distance));
}

float GourdShotRules::GetProjectileDamage(const GourdShot& shot, const GourdProjectile& projectile) {
    // 目覚めた弾は、距離で減らない。
    const float base = projectile.awakened ? shot.damage * std::max(0.0f, shot.awakenDamageScale)
                                           : GetDamageAtDistance(shot, projectile.distance);
    return base * (projectile.fire ? std::max(0.0f, shot.fireShotDamageScale) : 1.0f);
}

float GourdShotRules::GetSpeedAtDistance(const GourdShot& shot, float distance) {
    const float ratio = VectorMath::Clamp01(distance / std::max(shot.range, 0.1f));
    return shot.initialSpeed * (1.0f - (1.0f - shot.finalSpeedRatio) * ratio);
}

float GourdShotRules::GetRadiusAtDistance(const GourdShot& shot, float distance) {
    return shot.projectileRadius * (1.0f + (shot.finalRadiusScale - 1.0f) * GetFalloffFraction(shot, distance));
}

float GourdShotRules::GetDensityAtDistance(const GourdShot& shot, float distance) {
    return 1.0f - (1.0f - shot.finalDensityRatio) * GetFalloffFraction(shot, distance);
}

int GourdShotRules::GetRepeatFrames(const GourdShot& shot, int chainShots) {
    const float speedUp =
        std::min(std::max(shot.rapidMax, 1.0f),
                 1.0f + std::max(shot.rapidAccel, 0.0f) * static_cast<float>(std::max(chainShots - 1, 0)));
    const int frames = static_cast<int>(std::lround(static_cast<float>(shot.repeatFrames) / speedUp));
    return std::max({1, shot.rapidMinFrames, frames});
}

bool GourdShotRules::IsFiring(const GourdShot& shot) { return shot.phase != GourdShotPhase::Idle; }

uint32_t GourdShotRules::GetActiveProjectileCount(const GourdShot& shot) {
    return static_cast<uint32_t>(std::count_if(shot.projectiles.begin(), shot.projectiles.end(),
                                               [](const GourdProjectile& projectile) { return projectile.active; }));
}

bool GourdShotRules::IsWindingUp(const GourdShot& shot) { return shot.phase == GourdShotPhase::Windup; }

bool GourdShotRules::IsChaining(const GourdShot& shot) {
    // 後隙を延ばして連射を待つのと同じ見方（GourdShotSystem の EndRecovery）。
    // 単発（rapidFire 切）は連射を待たない：後隙が明けたら終え、押し続けていれば構え直す。
    return shot.rapidFire && shot.phase == GourdShotPhase::Recovery && (shot.attackHeld || shot.attackBuffer > 0) &&
           shot.processedTick <= shot.nextFireTick;
}

uint64_t GourdShotRules::GetShotsFired(const GourdShot& shot) { return shot.shotsFired; }

HIKARI::GameProjectFloat3 GourdShotRules::GetAimOrigin(const GourdShot& shot) { return shot.aimOrigin; }

HIKARI::GameProjectFloat3 GourdShotRules::GetAimDirection(const GourdShot& shot) { return shot.aimDirection; }

void GourdShotRules::ReserveFluidDomains(GourdShot& shot, size_t count) { shot.reservedDomains = count; }

void GourdShotRules::SetAwakened(GourdShot& shot, bool awakened) { shot.awakened = awakened; }

void GourdShotRules::SetFogStill(GourdShot& shot, bool still) { shot.fogStill = still; }

bool GourdShotRules::IsAwakened(const GourdShot& shot) { return shot.awakened && shot.awakenEnabled; }

int GourdShotRules::GetWindupFrames(const GourdShot& shot) {
    return IsAwakened(shot) ? std::max(0, shot.awakenWindupFrames) : shot.windupFrames;
}

float GourdShotRules::GetSmokeCost(const GourdShot& shot) {
    return IsAwakened(shot) ? shot.awakenSmokeCost : shot.smokeCost;
}

} // namespace Project_TD2_2
