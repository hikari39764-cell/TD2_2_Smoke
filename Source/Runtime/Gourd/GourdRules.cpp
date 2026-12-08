#include "GourdRules.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2 {
namespace {

// 火弾の始まり・延長・終わりを記録する（検証が読む）。cause は fire（場の火）・blade（火の刃）・
// time（時間切れ）。before は変わる前の残り秒。
void LogFireShot(const Gourd& gourd, const char* event, const char* cause, float before) {
    GameLog::InfoBounded<224>(
        "Gourd", "FireShot tick=%llu event=%s cause=%s remaining=%.3f before=%.3f duration=%.3f areaPending=%.3f",
        static_cast<unsigned long long>(gourd.processedTick), event, cause, static_cast<double>(gourd.fireShotSeconds),
        static_cast<double>(before), static_cast<double>(GourdRules::GetFireShotDuration(gourd)),
        static_cast<double>(gourd.fireAreaPending));
}

// 残りを fireShotDuration へ戻す（短い残りを延ばすだけ。それより長くは積まない）。
void RefreshFireShot(Gourd& gourd, const char* cause) {
    const float duration = GourdRules::GetFireShotDuration(gourd);
    if (!(duration > 0.0f))
        return;
    const float before = gourd.fireShotSeconds;
    gourd.fireShotSeconds = std::max(before, duration);
    LogFireShot(gourd, before > 0.0f ? "extend" : "start", cause, before);
}

} // namespace

void GourdRules::Initialize(Gourd& gourd) {
    if (gourd.initialized)
        return;
    gourd.storedSmoke = std::clamp(gourd.initialSmoke, 0.0f, GetCapacity(gourd));
    gourd.initialized = true;
}

float GourdRules::GetSmoke(const Gourd& gourd) {
    return std::clamp(gourd.initialized ? gourd.storedSmoke : gourd.initialSmoke, 0.0f, GetCapacity(gourd));
}

float GourdRules::GetCapacity(const Gourd& gourd) { return std::max(0.0f, gourd.capacity); }
float GourdRules::GetSmokePerVolume(const Gourd& gourd) { return std::max(0.0f, gourd.smokePerVolume); }

bool GourdRules::IsFull(const Gourd& gourd) {
    return GetCapacity(gourd) > 0.0f && GetSmoke(gourd) >= GetCapacity(gourd);
}

bool GourdRules::IsRoomLeft(float room) {
    // 空きがこれより少なければ満杯と見る（煙の足し引きの丸めで、ほぼ満杯のまま吸い続けないように）。
    constexpr float kAbsorbRoomEpsilon = 0.01f;
    return room > kAbsorbRoomEpsilon;
}

bool GourdRules::HasRoomToAbsorb(const Gourd& gourd) { return IsRoomLeft(GetCapacity(gourd) - GetSmoke(gourd)); }

bool GourdRules::IsBlocked(const Gourd& gourd) { return !gourd.absorbWhenFull && !HasRoomToAbsorb(gourd); }

bool GourdRules::CanTakeIn(const Gourd& gourd) { return IsAbsorbing(gourd) && !IsBlocked(gourd); }

float GourdRules::GetCatchRoom(const Gourd& gourd) {
    return gourd.absorbWhenFull ? std::numeric_limits<float>::max() : GetCapacity(gourd) - GetSmoke(gourd);
}

bool GourdRules::StepBlocked(Gourd& gourd, float dt) {
    if (!IsAbsorbing(gourd) || !IsBlocked(gourd)) {
        gourd.blockedSeconds = 0.0f;
        return false;
    }
    const bool began = !(gourd.blockedSeconds > 0.0f);
    gourd.blockedSeconds += std::max(dt, 0.0f);
    if (!began)
        return false;
    ++gourd.blockedCount;
    GameLog::InfoBounded<160>("Gourd", "AbsorbBlocked tick=%llu smoke=%.3f capacity=%.3f count=%llu",
                              static_cast<unsigned long long>(gourd.processedTick),
                              static_cast<double>(GetSmoke(gourd)), static_cast<double>(GetCapacity(gourd)),
                              static_cast<unsigned long long>(gourd.blockedCount));
    return true;
}

bool GourdRules::TryConsumeSmoke(Gourd& gourd, float amount) {
    Initialize(gourd);
    if (!std::isfinite(amount) || amount < 0.0f || GetSmoke(gourd) < amount)
        return false;
    gourd.storedSmoke = GetSmoke(gourd) - amount;
    return true;
}

float GourdRules::AddSmoke(Gourd& gourd, float amount) {
    Initialize(gourd);
    if (!std::isfinite(amount) || amount <= 0.0f)
        return 0.0f;
    const float before = GetSmoke(gourd);
    gourd.storedSmoke = std::min(GetCapacity(gourd), before + amount);
    return gourd.storedSmoke - before;
}

void GourdRules::NotifyCatch(Gourd& gourd, int count, bool fire, bool small) {
    if (count <= 0)
        return;
    gourd.catchCount += static_cast<uint64_t>(count);
    gourd.catchFire = fire;
    gourd.catchSmall = small;
}

void GourdRules::NotifyBite(Gourd& gourd, int count, bool fire, HIKARI::GameProjectFloat3 position) {
    if (count <= 0)
        return;
    gourd.biteCount += static_cast<uint64_t>(count);
    gourd.biteFire = fire;
    gourd.bitePosition = position;
}

void GourdRules::NotePull(Gourd& gourd, float progress) { gourd.pullProgress = VectorMath::Clamp01(progress); }

void GourdRules::NotifySwallowing(Gourd& gourd) {
    // StepSwallow が次の tick の始めに 1 減らすので、1 足しておく（呼ばれている間は 0 にならない）。
    gourd.swallowFrames = std::max(0, gourd.swallowTailFrames) + 1;
}

void GourdRules::StepSwallow(Gourd& gourd) {
    gourd.swallowFrames = std::max(0, gourd.swallowFrames - 1);
    // 引き込みの進みは、ボスの規則がこの tick に入れ直さなければ 0（引き込んでいない）。
    gourd.pullProgress = 0.0f;
}

bool GourdRules::IsSwallowing(const Gourd& gourd) { return gourd.swallowFrames > 0; }

void GourdRules::AddAbsorbedFireArea(Gourd& gourd, float area) {
    if (!std::isfinite(area) || area <= 0.0f)
        return;
    const float trigger = std::max(0.0f, gourd.fireShotTriggerArea);
    gourd.fireAreaPending += area;
    if (gourd.fireAreaPending < trigger)
        return;
    // 1 tick に何度届いても、戻すのは 1 回（残りは長さより多く積まない）。届かなかった端数は次へ持ち越す。
    gourd.fireAreaPending = trigger > 0.0f ? std::fmod(gourd.fireAreaPending, trigger) : 0.0f;
    RefreshFireShot(gourd, "fire");
}

void GourdRules::NotifyFireCatch(Gourd& gourd, int count) {
    if (count > 0)
        RefreshFireShot(gourd, "blade");
}

void GourdRules::StepFireShot(Gourd& gourd, float dt) {
    if (!(gourd.fireShotSeconds > 0.0f) || !(dt > 0.0f))
        return;
    const float before = gourd.fireShotSeconds;
    gourd.fireShotSeconds = std::max(0.0f, before - dt);
    if (gourd.fireShotSeconds <= 0.0f)
        LogFireShot(gourd, "end", "time", before);
}

bool GourdRules::IsFireShot(const Gourd& gourd) { return gourd.fireShotSeconds > 0.0f || gourd.testFireShot; }
float GourdRules::GetFireShotSeconds(const Gourd& gourd) {
    return std::max(gourd.testFireShot ? gourd.fireShotDuration : 0.0f, gourd.fireShotSeconds);
}
float GourdRules::GetFireShotDuration(const Gourd& gourd) { return std::max(0.0f, gourd.fireShotDuration); }

bool GourdRules::IsAbsorbing(const Gourd& gourd) { return gourd.absorbing; }
bool GourdRules::IsAbsorbCommitted(const Gourd& gourd) {
    return gourd.absorbPhase == GourdAbsorbPhase::Windup || gourd.absorbPhase == GourdAbsorbPhase::Absorbing;
}

bool GourdRules::WantsAbsorb(const Gourd& gourd) { return gourd.absorbHeld || gourd.absorbBuffer > 0; }

void GourdRules::CancelAbsorbRecovery(Gourd& gourd) {
    if (gourd.absorbPhase != GourdAbsorbPhase::Recovery)
        return;
    EnterAbsorbPhase(gourd, GourdAbsorbPhase::Idle);
}

void GourdRules::EnterAbsorbPhase(Gourd& gourd, GourdAbsorbPhase phase) {
    gourd.absorbPhase = phase;
    gourd.absorbPhaseFrames = 0;
}

HIKARI::GameProjectFloat3 GourdRules::GetMouthPosition(const Gourd& gourd) { return gourd.mouthPosition; }

void GourdRules::AddRecoil(Gourd& gourd, HIKARI::GameProjectFloat3 direction, float distance, int frames) {
    if (frames <= 0 || !std::isfinite(distance) || distance < 0.0f || !std::isfinite(direction.x) ||
        !std::isfinite(direction.y) || !std::isfinite(direction.z))
        return;
    const float length = std::hypot(direction.x, direction.y, direction.z);
    if (!std::isfinite(length) || length <= 0.0f)
        return;
    const float count = static_cast<float>(frames);
    // 再射撃は現在位置から新しい最大変位へ進め、連射で反動を無限に積み重ねない。
    gourd.recoilPerFrame = {(direction.x / length * distance - gourd.recoilOffset.x) / count,
                            (direction.y / length * distance - gourd.recoilOffset.y) / count,
                            (direction.z / length * distance - gourd.recoilOffset.z) / count};
    gourd.recoilVelocity = {};
    gourd.recoilFramesLeft = frames;
}

void GourdRules::SetAimOverride(Gourd& gourd, HIKARI::GameProjectFloat3 direction) {
    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) || !std::isfinite(direction.z))
        return;
    const float length = std::hypot(direction.x, direction.y, direction.z);
    if (!std::isfinite(length) || length <= 0.0f)
        return;
    gourd.aimOverrideDirection = {direction.x / length, direction.y / length, direction.z / length};
    gourd.aimOverridePending = true;
}

void GourdRules::SetShowPose(Gourd& gourd, HIKARI::GameProjectFloat3 position, HIKARI::GameProjectQuaternion rotation,
                             float scale, int frames) {
    const float length = std::sqrt(rotation.x * rotation.x + rotation.y * rotation.y + rotation.z * rotation.z +
                                   rotation.w * rotation.w);
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) ||
        !std::isfinite(length) || length <= 0.0f || !std::isfinite(scale) || frames <= 0)
        return;
    gourd.showPosition = position;
    gourd.showRotation = {rotation.x / length, rotation.y / length, rotation.z / length, rotation.w / length};
    gourd.showScale = std::max(scale, 0.01f);
    // 描画のフレームの始めに 1 減らしてから見るので、1 つ多く持つ。
    gourd.showFrames = frames + 1;
}

void GourdRules::ReceiveRemovedSmoke(Gourd& gourd, double removedTotal) {
    Initialize(gourd);
    gourd.removedDelta = 0.0;
    if (!std::isfinite(removedTotal) || removedTotal < 0.0)
        return;
    // 渡された累計が再開した場合は、新しい累計を次の増分とする。
    gourd.removedDelta = removedTotal >= gourd.lastRemovedTotal ? removedTotal - gourd.lastRemovedTotal : removedTotal;
    gourd.lastRemovedTotal = removedTotal;
    // 描画のフレームでは煙の量を変えず、次の固定 tick の始めに入れる。
    gourd.pendingSmoke += gourd.removedDelta * static_cast<double>(std::max(0.0f, gourd.smokePerVolume));
}

void GourdRules::ApplyPendingSmoke(Gourd& gourd) {
    Initialize(gourd);
    if (gourd.pendingSmoke <= 0.0)
        return;
    gourd.storedSmoke = static_cast<float>(std::clamp(static_cast<double>(GetSmoke(gourd)) + gourd.pendingSmoke, 0.0,
                                                      static_cast<double>(GetCapacity(gourd))));
    gourd.pendingSmoke = 0.0;
}

} // namespace Project_TD2_2
