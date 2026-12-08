#pragma once

#include <cstdint>

#include "HIKARI/Game.h"
#include "../Common/VectorMath.h"
#include "../Player/Feedback.h"

namespace Project_TD2_2 {

struct FightEndScreen;

// 勝ちの字の霧の、動いている間の状態（保存しない）。
struct FightEndSmokeState {
    // 勝つ前の描画カメラ（直前の 2 フレームと、その間の秒）。勝った時のカメラの動きを、ここから続けて止める。
    bool seen = false;
    bool seenBefore = false;
    HIKARI::GameProjectCameraPose last{};
    HIKARI::GameProjectCameraPose before{};
    float lastDt = 0.0f;
    // 止めるカメラ：起点の姿勢と、止まるまでに進む量。出した姿勢（揺れの前）と、止まりきった姿勢（霧を置く基準）。
    bool holding = false;
    HIKARI::GameProjectCameraPose base{};
    VectorMath::Vec3 drift{};
    VectorMath::Vec3 targetDrift{};
    float lookUpRadians = 0.0f;
    float holdSeconds = 0.0f;
    HIKARI::GameProjectCameraPose submitted{};
    bool submittedValid = false;
    bool restFrozen = false;
    HIKARI::GameProjectCameraPose rest{};
    // 霧の域：置いた所と向き（局所の x 右・y 上・z 手前）。
    HIKARI::GameProjectVfxHandle smoke{};
    bool placed = false;
    float placedSeconds = 0.0f;
    VectorMath::Vec3 center{};
    VectorMath::Vec3 right{};
    VectorMath::Vec3 up{};
    VectorMath::Vec3 back{};
    // 叩きつけ：済んだか。揺れ。
    bool slammed = false;
    Feedback::CameraShake shake{};
    // 確かめの記録を出してからのフレーム数。
    int traceFrames = 0;
};

namespace FightEndSmoke {

// 叩きつけの時刻（勝ってからの秒）。霧の資産が無ければ負。
float SlamSeconds(const FightEndScreen& screen);

// 勝ちの間（time は勝ってからの実時間の秒）に毎フレーム呼ぶ：カメラを止め、霧を置いて集め、叩きつけの手応えを出す。
// coverStarted は覆いへ沈み始めたか（霧を消していく）。
void Step(HIKARI::WorldView& world, HIKARI::ObjectView object, FightEndScreen& screen, float time, float dt,
          bool coverStarted);

// 勝ちでない間に毎フレーム呼ぶ：描画カメラを覚え、前の勝ちの霧を片付ける。
void Watch(HIKARI::WorldView& world, FightEndScreen& screen, float dt);

} // namespace FightEndSmoke

} // namespace Project_TD2_2
