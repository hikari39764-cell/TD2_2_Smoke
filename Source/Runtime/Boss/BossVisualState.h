#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "HIKARI/Project/ValueTypes.h"
#include "HIKARI/Project/VfxTypes.h"
#include "BossFireOrbState.h"
#include "BossWaveTypes.h"
#include "../Player/Feedback.h"

namespace Project_TD2_2 {

// 同時に見せる斬撃のエフェクトの枠。1 つが流体域を 1 つ使う。流体域は 1 フレームに 6 個まで（画質「均衡」）で、
// 場の霧・吸い口・砲撃と分け合う（出している間は砲撃の枠を同じ数だけ減らす）。
inline constexpr size_t kBossSlashEffectCapacity = 2;
// 同時に見せる霧の弾（投げナイフ・煙弾）の本体のエフェクトの枠。これも 1 つが流体域を 1 つ使う（扇の 3 発ぶん）。
// 流体域は 1 フレームに 6 個までで、場の霧・場の火・胴の煙・燃える刀身で 3〜4 個は埋まっている。
inline constexpr size_t kBossMistShotCapacity = 3;

// 引爆の導火の光を同時に走らせる本数の枠（刺した所から遠い団へ地面を走る。流体域は使わない）。
inline constexpr size_t kBossFuseCapacity = 8;

// 導火の光 1 本：走って行く先の爆発（boss.detonation.blasts の添字。-1 は走っていない）と、着いた後に残った光の
// 筋が消えるのを待つ残り秒と、最後に置いた所。
struct BossFuseEffect {
    HIKARI::GameProjectVfxPlaybackHandle handle{};
    int blast = -1;
    float linger = 0.0f;
    HIKARI::GameProjectFloat3 position{};
};

// 炎爆の小さい火球の着弾の輪 1 つを見せるエフェクト（流体を持たない軽い輪）：輪の id、輪が消えた後に薄れる残り秒
// （負は広がっている間）、大きさの倍率、中心。
struct BossRainRingEffect {
    HIKARI::GameProjectVfxPlaybackHandle handle{};
    uint64_t id = 0;
    float fade = -1.0f;
    float scale = 0.0f;
    HIKARI::GameProjectFloat3 center{};
};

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
    float fadeSeconds = 0.0f;
    float impactSeconds = 0.0f;
    // 光の層の大きさ（1＝出ている、0＝消えた）。刃を出すのをやめたら数フレームで 0 へ縮める。
    float glow = 1.0f;
    // 噛まれた瞬間の光の膨らみ（absorbBiteGlow から 0 へ引く。光の層の大きさに足す）と、引き込みの尾のエフェクト。
    float bite = 0.0f;
    // 刃の芯の線と面に貼った層の明るさ（1＝そのまま、0＝消す）。飛んで来る刃を正面から見るほど 0 へ寄せる。
    float face = 1.0f;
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
// その場に残って尾になる）。飛んでいる間はエフェクト側の速度で進む。弾が消えた・吸い込みに捕まったら、その場に止めて
// 煙を出すのをやめ、域に残った煙が消えるまで待ってから止める（域ごと急に消さない・口へは引き寄せない）。
struct BossMistShotEffect {
    HIKARI::GameProjectVfxPlaybackHandle handle{};
    uint64_t waveId = 0;
    bool flying = false;
    // 煙を出す量（1＝飛んでいる時）と、頭の光の大きさ（1＝出ている、0＝消えた）。
    float fly = 1.0f;
    float glow = 1.0f;
    float fadeSeconds = 0.0f;
    float travelled = 0.0f;
};

// ボスの煙とエフェクトの見せ方の状態（Boss::fx）。剣・胴の煙の位置と量は固定 tick で決め、エフェクトの再生は描画の
// フレームで扱う。保存しない。
struct BossEffectState {
    // 胴の煙：動いた跡の量・いまの出す量・前の位置。
    float bodyTrail = 0.0f;
    float bodySmokeRate = 0.0f;
    HIKARI::GameProjectFloat3 lastBodyPosition{};
    // 描画フレームで使う剣の位置（固定 tick で決める）
    bool swordSmoke = false;
    // 前のフレームに剣が燃えていたか（点火の瞬間を見つける。BossVisuals が使う）。
    bool bladeWasLit = false;
    float swordSmokeRate = 0.0f;
    HIKARI::GameProjectFloat3 swordInner{};
    HIKARI::GameProjectFloat3 swordOuter{};
    std::array<HIKARI::GameProjectVfxPlaybackHandle, kBossWaveCapacity> waveVfx{};
    std::array<HIKARI::GameProjectVfxPlaybackHandle, kBossWaveCapacity> knifeVfx{};
    std::array<BossMistShotEffect, kBossMistShotCapacity> mistShots{};
    std::array<uint64_t, kBossWaveCapacity> waveVfxId{};
    HIKARI::GameProjectVfxPlaybackHandle ringVfx{};
    // 叩きつけの爆発のエフェクト（2 回ぶん。域が消えるまで、流体域の枠に数える）。
    std::array<HIKARI::GameProjectVfxPlaybackHandle, 2> burstVfx{};
    size_t burstCursor = 0;
    uint64_t ringVfxId = 0;
    // 出ている輪が流体域を持つか（炎爆の着弾の輪の軽い版は持たない。流体域の枠に数えない）。
    bool ringFluid = true;
    // 輪が消えた後、炎が消えるのを待っている残り時間（秒。負は輪が広がっている間）。
    float ringFade = -1.0f;
    float ringScale = 0.0f;
    HIKARI::GameProjectFloat3 ringCenter{};
    // 炎爆の小さい火球の着弾の輪（輪ごとに 1 つ）。
    std::array<BossRainRingEffect, kBossFireRainCapacity> rainRings{};
    std::array<BossSlashEffect, kBossSlashEffectCapacity> slashEffects{};
    HIKARI::GameProjectVfxPlaybackHandle swordVfx{};
    // 回転連撃で刺した回数のうち、火柱を出した分（boss.spinCombo.plantCount が増えたら出す）。
    uint32_t plantSeen = 0;
    // 引爆の導火の光と、割り当てた引爆の刺した tick（新しい引爆が始まったら選び直す）。
    std::array<BossFuseEffect, kBossFuseCapacity> fuses{};
    uint64_t fuseStart = 0;
    // 回転連撃の渦：刀先の向き（ボスの足元から見た角、ラジアン）を最後に測った tick と角、刀先が回る速さ（向き付き、
    // ラジアン/秒。滑らかにした値）と、いまの渦の強さ（向き付き、-1〜1）。
    uint64_t vortexTick = 0;
    float vortexAngle = 0.0f;
    float vortexRate = 0.0f;
    float vortex = 0.0f;
    // 流体を持たない技のエフェクトを、最初の描画フレームに一度読み込んだか（WarmUp）。
    bool warmed = false;
    // 炎爆の火の玉そのもの：掲げている・空へ上る間の火の玉と、落ちて来る間の落ちる火球の姿。
    HIKARI::GameProjectVfxPlaybackHandle fireOrbVfx{};
    HIKARI::GameProjectVfxPlaybackHandle fireOrbFallVfx{};
    // 炎爆の降っている小さい火球（規則の枠と同じ並び）と、その枠でいま出している火球の通し番号（0 は出していない）。
    std::array<HIKARI::GameProjectVfxPlaybackHandle, kBossFireRainCapacity> fireRainVfx{};
    std::array<uint32_t, kBossFireRainCapacity> fireRainSerial{};
    // 空へ放った回数と、現れた小さい火球の通し番号のうち、光を出し終えた所（増えたら光を出す）。
    uint32_t fireLaunchSeen = 0;
    uint32_t fireBallSeen = 0;
};

// 規則（固定 tick）が立て、描画フレームの手応え（BossFeedback）が使ったら消す要求（Boss::feedback）。保存しない。
struct BossFeedbackRequests {
    // 崩れ・気絶に入った。
    bool breakPending = false;
    Feedback::CameraShake breakShake{};
    // 叩きつけの爆発の手応え（揺れ・振動）を、次の描画フレームで出す印と、その強さ・揺れ。
    bool burstPending = false;
    float burstScale = 1.0f;
    Feedback::CameraShake burstShake{};
    // 斬撃・霧の弾を放った tick に、手応えの強さ（0〜1。距離で弱めた後）を入れ、使ったら 0 へ戻す。
    float releasePending = 0.0f;
    Feedback::CameraShake releaseShake{};
};

} // namespace Project_TD2_2
