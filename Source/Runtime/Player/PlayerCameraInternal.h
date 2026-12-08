#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/WorldView.h"
#include "../Common/VectorMath.h"
#include "Player.h"

// PlayerCamera の実装を分けた各 .cpp（本体・ロック・自由視点・壁よけ・確かめの記録）が共有する、内部だけの宣言。
namespace Project_TD2_2::PlayerCameraDetail {

using Vec3 = HIKARI::GameProjectFloat3;

constexpr float kNoSpeedLimit = std::numeric_limits<float>::infinity();

// このフレームのカメラの追い方と見上げの限度（度）、見せ方の目標。外部の要求（騎乗中など）があればそれ、
// 無ければ Player の値（見せ方は Player の値へ戻す）。
struct CameraLimits {
    float followSeconds = 0.0f;
    float verticalSeconds = 0.0f;
    float verticalDeadZone = 0.0f;
    float minPitch = 0.0f;
    float maxPitch = 0.0f;
    bool requested = false;
    PlayerCameraShape shape{};
    float fovKickRadians = 0.0f;
    float shapeSeconds = 0.0f;
    float fovSeconds = 0.0f;
    float rollSeconds = 0.0f;
};

// 二人の構図。ロック中に TrackTarget が向きを決めるのに使う、このフレームの値。
struct LockShot {
    float angle = 0.0f;        // 二人を結ぶ線から外す角 (rad)
    float side = 1.0f;         // 画面でプレイヤーが立つ側（+1 右、−1 左。移る間は間の値）
    float sideOffset = 0.0f;   // 軸の横ずらし (m。負で左)
    float distance = 0.0f;     // 軸から視点までの水平の距離 (m)
    float tanHalfWidth = 1.0f; // 画面の横の半分の画角の tan
};

// ロックの見せ方。近さ（1 で近い）とロックの重みで、Player の値から混ぜた、このフレームの値。
struct LockFraming {
    float distanceAdd = 0.0f; // 見せ方の距離に足す (m)
    float rise = 0.0f;        // 軸を上げる (m)
    float lookUp = 0.0f;      // 見る向きだけの見上げ (rad)
};

// 臨界減衰のばね。目標が急に動いても、出だしも止まり際もなめらかに追う。maximumSpeed は追う速さの上限。
inline float SmoothDamp(float current, float target, float& velocity, float smoothSeconds, float maximumSpeed,
                        float dt) {
    if (dt <= 0.0f)
        return current;
    if (smoothSeconds <= 0.0001f) {
        velocity = 0.0f;
        return target;
    }
    const float omega = 2.0f / smoothSeconds;
    const float x = omega * dt;
    // exp(-x) の 3 次の近似（Unity の SmoothDamp と同じ）。
    const float decay = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
    const float limit = maximumSpeed * smoothSeconds;
    const float change = std::clamp(current - target, -limit, limit);
    const float reachable = current - change;
    const float step = (velocity + omega * change) * dt;
    velocity = (velocity - omega * step) * decay;
    float result = reachable + (change + step) * decay;
    // 目標を行き過ぎたら、そこで止める。
    if ((target - current > 0.0f) == (result > target)) {
        result = target;
        velocity = 0.0f;
    }
    return result;
}

// 角度（rad）の版。近いほうの回りで追う。
inline float SmoothDampAngle(float current, float target, float& velocity, float smoothSeconds, float maximumSpeed,
                             float dt) {
    return SmoothDamp(current, current + std::remainder(target - current, VectorMath::kTau), velocity, smoothSeconds,
                      maximumSpeed, dt);
}

// a 以下で 0、b 以上で 1、その間はなめらかに（a ≥ b なら a で切り替える）。
inline float SmoothstepBetween(float a, float b, float x) {
    if (b <= a)
        return x < a ? 0.0f : 1.0f;
    return VectorMath::Smoothstep((x - a) / (b - a));
}

// --- ロック（PlayerCameraLock.cpp） ---

// ロックオン中に見る点（PlayerRules::LockAimPoint。照準と同じ点）。ロックしていない・対象が無い時は false。
bool LockPoint(HIKARI::WorldView& world, const Player& player, Vec3& outPoint);
// 対象が跳んだ（一瞬で離れた所へ現れた・切り替わった）かを見て、向き直しの間かを決める。
void NoteLockJump(Player& player, Vec3 targetPoint);
// 対象との水平の距離から、近さとロックの重みをならす。composing でない間は重みを 0 へ戻す。
LockFraming StepLockFraming(Player& player, bool composing, float flatDistance, float dt);
// ボスの突っ込みで、カメラを下げて上げる量を framing に足す。
void StepLockRush(Player& player, bool active, Vec3 body, Vec3 targetPoint, float dt, LockFraming& framing);
// プレイヤーから対象への水平の向き（単位ベクトル）。近すぎて決まらない時は false。
bool LineForward(Vec3 body, Vec3 targetPoint, Vec3& outForward);
void StepLockSide(Player& player, bool active, bool hasLine, Vec3 lineForward, float dt);
void StepMoveForward(Player& player, bool active, bool hasLine, Vec3 lineForward);
LockShot MakeLockShot(HIKARI::WorldView& world, const Player& player, float sideOffset, float distance);
void TrackTarget(Player& player, const CameraLimits& limits, Vec3 targetPoint, float dt, const LockShot* shot);
void DrawLockMarker(HIKARI::WorldView& world, Player& player, const HIKARI::GameProjectCameraPose& pose, bool show,
                    Vec3 point, float dt);

// --- 自由視点（PlayerCameraFree.cpp） ---

// 戻り値は、このフレームに視点の入力があったか（自由視点の自動の動きを止める）。
bool FreeLook(HIKARI::WorldView& world, Player& player, const CameraLimits& limits, float dt);
void StopFreeAuto(Player& player);
void StepFreeAuto(Player& player, const CameraLimits& limits, bool looked, bool resetRequested, float dt);
void StepBossAware(Player& player, bool requested, bool hold, Vec3 body, float dt);

// --- 壁よけ（PlayerCameraCollision.cpp） ---

// 軸のずらしと軸から視点までの距離を、壁・岩・地形に当たった所の手前まで縮める。axis を縮めた所へ動かし、距離を返す。
float AvoidWalls(HIKARI::WorldView& world, uint64_t self, Player& player, Vec3 base, Vec3 back, float distance,
                 float dt, Vec3& axis);

// --- 確かめの記録（PlayerCameraTrace.cpp） ---

void Trace(HIKARI::WorldView& world, Player& player, Vec3 body, bool locked, Vec3 submittedEye, float distance,
           float fovRadians, float followSeconds, float dt);

} // namespace Project_TD2_2::PlayerCameraDetail
