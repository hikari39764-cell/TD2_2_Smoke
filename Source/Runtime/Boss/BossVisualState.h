#pragma once

#include <cstddef>
#include <cstdint>

#include "HIKARI/Project/ValueTypes.h"
#include "HIKARI/Project/VfxTypes.h"

namespace Project_TD2_2 {

// 同時に見せる斬撃のエフェクトの枠。1 つが流体域を 1 つ使う。流体域は 1 フレームに 6 個まで（画質「均衡」）で、
// 場の霧・吸い口・砲撃と分け合う（出している間は砲撃の枠を同じ数だけ減らす）。
inline constexpr size_t kBossSlashEffectCapacity = 2;
// 同時に見せる霧の弾（投げナイフ・煙弾）の本体のエフェクトの枠。これも 1 つが流体域を 1 つ使う（扇の 3 発ぶん）。
// 流体域は 1 フレームに 6 個までで、場の霧・場の火・胴の煙・燃える刀身で 3〜4 個は埋まっている。
inline constexpr size_t kBossMistShotCapacity = 3;

// 飛んでいる斬撃 1 つを見せるエフェクト（自前の流体域を持つ三日月の霧）。斬撃が消えた後も、残った霧が消えるまで飛ばす。
struct BossSlashEffect {
    HIKARI::GameProjectVfxPlaybackHandle handle{};
    uint64_t waveId = 0;
    bool flying = false;
    bool struck = false;
    // 吸い込みに捕まって、口へ引き込まれている（入りきった後は、その場で短く消える）。
    bool captured = false;
    // 刃の霧の源の量（1＝飛んでいる時。引き込みの間は弱める）と、幅のほかの向きを細くする倍率（1＝そのまま）。
    float fly = 1.0f;
    float pinch = 1.0f;
    // 引き込みの進み（0〜1。入りきった後は 1）と、捕まった時の幅の向き・幅（域に残った両翼の霧を口へ押し寄せるのに
    // 使う）。
    float pullProgress = 0.0f;
    HIKARI::GameProjectFloat3 pullAcross{1.0f, 0.0f, 0.0f};
    float pullWidth = 0.0f;
    float fadeSeconds = 0.0f;
    float impactSeconds = 0.0f;
    // 光の層の大きさ（1＝出ている、0＝消えた）。刃を出すのをやめたら数フレームで 0 へ縮める。
    float glow = 1.0f;
    // 噛まれた瞬間の光の膨らみ（absorbBiteGlow から 0 へ引く。光の層の大きさに足す）と、引き込みの尾のエフェクト。
    float bite = 0.0f;
    HIKARI::GameProjectVfxPlaybackHandle trail{};
    // 捕まった刃が火の刃か（尾の色。入り切った後も、残った粒の色を変えない）。
    bool trailFire = false;
    float travelled = 0.0f;
    float scale = 1.0f;
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 velocity{};
    HIKARI::GameProjectQuaternion rotation{0.0f, 0.0f, 0.0f, 1.0f};
};

// 霧の弾 1 発の本体のエフェクト。弾ごとに、付いて動く細かい流体域を 1 つ持つ（域は後ろへ長く、弾の頭の源から出た煙は、
// その場に残って尾になる）。飛んでいる間はエフェクト側の速度で進み、捕まった後は規則の位置へ毎フレーム置く。
// 弾が消えたら、煙を出すのをやめて、域に残った煙が消えるまでその場で待ってから止める（域ごと急に消さない）。
struct BossMistShotEffect {
    HIKARI::GameProjectVfxPlaybackHandle handle{};
    uint64_t waveId = 0;
    bool flying = false;
    bool captured = false;
    // 煙を出す量（1＝飛んでいる時）と、頭の光の大きさ（1＝出ている、0＝消えた）。
    float fly = 1.0f;
    float glow = 1.0f;
    float fadeSeconds = 0.0f;
    float travelled = 0.0f;
    float scale = 1.0f;
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectQuaternion rotation{0.0f, 0.0f, 0.0f, 1.0f};
};

} // namespace Project_TD2_2
