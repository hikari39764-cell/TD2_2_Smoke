#pragma once

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2::VectorMath {

using Vec3 = HIKARI::GameProjectFloat3;
using Quat = HIKARI::GameProjectQuaternion;

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTau = 2.0f * kPi;
inline constexpr float kRadiansPerDegree = kPi / 180.0f;
// 霧や火の点を、向きが重ならないように散らす黄金角（ラジアン）。
inline constexpr float kGoldenAngle = 2.399963f;

inline Vec3 Add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 Difference(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 Scale(Vec3 a, float value) { return {a.x * value, a.y * value, a.z * value}; }
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Length(Vec3 a) { return std::sqrt(Dot(a, a)); }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3 Lerp(Vec3 a, Vec3 b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}
inline float Clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }
// 0〜1 の外は抑え、両端でゆるむ 3 次の曲線。
inline float Smoothstep(float x) {
    const float t = Clamp01(x);
    return t * t * (3.0f - 2.0f * t);
}
// 0〜1 の外は抑え、始めが速く終わりでゆるむ 2 次の曲線。
inline float EaseOut(float x) {
    const float t = Clamp01(x);
    return 1.0f - (1.0f - t) * (1.0f - t);
}
// 0〜1 の外は抑え、両端で速さも加速も 0 になる 5 次の曲線。
inline float Smootherstep(float x) {
    const float t = Clamp01(x);
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}
// 時定数 seconds で目標へ近づく時に、dt 秒で縮める割合（0〜1。seconds が 0 以下なら一瞬で 1）。描画のフレームの
// 長さに寄らない。
inline float ExpFollow(float dt, float seconds) {
    return seconds <= 0.0f ? 1.0f : 1.0f - std::exp(-std::max(dt, 0.0f) / seconds);
}
// now から target へ、時定数 seconds で dt 秒ぶん近づけた値。
inline float Approach(float now, float target, float seconds, float dt) {
    return now + (target - now) * ExpFollow(dt, seconds);
}

inline Vec3 Normalize(Vec3 vector, Vec3 fallback) {
    const float length = std::sqrt(vector.x * vector.x + vector.y * vector.y + vector.z * vector.z);
    return length > 0.0f ? Scale(vector, 1.0f / length) : fallback;
}

// 単位方向 from を to へ、間の角度の割合 t（0〜1）だけ回した単位方向。成分ごとに混ぜるのと違い、向きの開きが大きくても
// 一定の速さで回り、長さが縮まない。正反対の時は、上（from が上下を向いている時は前）と直角の軸で回す。
inline Vec3 TurnToward(Vec3 from, Vec3 to, float t) {
    t = Clamp01(t);
    if (t <= 0.0f)
        return from;
    if (t >= 1.0f)
        return to;
    const float cosine = std::clamp(Dot(from, to), -1.0f, 1.0f);
    Vec3 axis = Cross(from, to);
    float length = Length(axis);
    if (length < 1e-4f) {
        if (cosine > 0.0f)
            return to;
        axis = Cross(from, std::fabs(from.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f});
        length = Length(axis);
    }
    axis = Scale(axis, 1.0f / length);
    const float angle = std::acos(cosine) * t;
    return Add(Scale(from, std::cos(angle)), Scale(Cross(axis, from), std::sin(angle)));
}

// 単位方向 from を to へ、最大 maxAngle（ラジアン）だけ回す。開きが maxAngle 以下か、ほぼ同じ向き（minAngle 以下）なら
// to をそのまま返す。
inline Vec3 TurnAtMost(Vec3 from, Vec3 to, float maxAngle, float minAngle) {
    const float angle = std::acos(std::clamp(Dot(from, to), -1.0f, 1.0f));
    if (angle <= maxAngle || angle <= minAngle)
        return to;
    return TurnToward(from, to, maxAngle / angle);
}

// y 軸まわりの回転（向き yaw は +Z が 0、+X が 90 度）。
inline Vec3 RotateY(Vec3 v, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return {v.x * c + v.z * s, v.y, -v.x * s + v.z * c};
}

// 水平な向き v に対して、水平面で直角の左の向き（RotateY(v, 90 度) の y を 0 にしたもの。長さは v の水平の長さ）。
inline Vec3 FlatLeft(Vec3 v) { return {v.z, 0.0f, -v.x}; }

// 回転（四元数）の合成 a・b、逆（長さ 1 の時）、ベクトルを回す、2 つの回転の間（短い方の向きで混ぜて長さ 1 に戻す。
// 近い回転の間を混ぜる用）。
inline Quat Multiply(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat Conjugate(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Vec3 Rotate(Quat q, Vec3 v) {
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = Scale(Cross(u, v), 2.0f);
    return Add(Add(v, Scale(t, q.w)), Cross(u, t));
}
inline Quat Nlerp(Quat a, Quat b, float t) {
    const float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    const float sign = dot < 0.0f ? -1.0f : 1.0f;
    Quat q{a.x + (b.x * sign - a.x) * t, a.y + (b.y * sign - a.y) * t, a.z + (b.z * sign - a.z) * t,
           a.w + (b.w * sign - a.w) * t};
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (length < 1e-6f)
        return a;
    return {q.x / length, q.y / length, q.z / length, q.w / length};
}

// 局所の +Y を単位方向へ向ける最短回転。ヒョウタンの口と、エフェクト資産の「前」が +Y。
inline HIKARI::GameProjectQuaternion RotationFromYAxis(Vec3 direction) {
    // 真下だけは回転軸が決まらないので明示する。
    if (direction.y <= -1.0f)
        return {1.0f, 0.0f, 0.0f, 0.0f};
    const float w = 1.0f + direction.y;
    const float length = std::sqrt(direction.z * direction.z + direction.x * direction.x + w * w);
    return {direction.z / length, 0.0f, -direction.x / length, w / length};
}

// 局所の +X を単位方向へ向ける最短回転。流体のエフェクト資産（弾・砲口・口の域）の「前」が +X。
inline HIKARI::GameProjectQuaternion RotationFromXAxis(Vec3 direction) {
    const float w = 1.0f + direction.x;
    const float length = std::sqrt(direction.y * direction.y + direction.z * direction.z + w * w);
    // 真後ろだけは回転軸が決まらないので明示する。
    if (length < 0.0001f)
        return {0.0f, 1.0f, 0.0f, 0.0f};
    return {0.0f, -direction.z / length, direction.y / length, w / length};
}

// 局所の +X・+Y・+Z を、x・y・z（互いに直角で長さ 1。x = y × z の向き）へ向ける回転。
inline Quat RotationFromAxes(Vec3 x, Vec3 y, Vec3 z) {
    const float trace = x.x + y.y + z.z;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        return {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s};
    }
    if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1.0f + x.x - y.y - z.z) * 2.0f;
        return {0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    }
    if (y.y > z.z) {
        const float s = std::sqrt(1.0f + y.y - x.x - z.z) * 2.0f;
        return {(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s};
    }
    const float s = std::sqrt(1.0f + z.z - x.x - y.y) * 2.0f;
    return {(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s};
}

// value の 3 つの成分を target[0..2] へ写す（描く側へ渡す float 3 つの並び）。
inline void Store(float target[3], Vec3 value) {
    target[0] = value.x;
    target[1] = value.y;
    target[2] = value.z;
}

} // namespace Project_TD2_2::VectorMath
