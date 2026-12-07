#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2 {

// 炎爆の火の玉の段階。
enum class BossFireOrbStage : uint8_t {
    // 火の玉が無い。
    None,
    // しゃがんで左手を地面に付け、地面から火を集めている（前隙）。
    Gather,
    // 左手の上に生まれ、掲げている間に育つ（1 つ目の当たりの窓の始めから、空へ放つまで）。
    Held,
    // 空へ放った：火の玉が空へ上って見えなくなり、小さい火球が順に空から降り、最後に火の玉そのものが落ちて来る
    // （技が終わっても、打ち切られても降りきる）。
    Rain
};

// 一度に降っている小さい火球の上限（Boss.fireRainCount の上限と同じ）。
inline constexpr size_t kBossFireRainCapacity = 12;

// 降っている小さい火球 1 つ。
struct BossFireRainBall {
    bool active = false;
    // 現れた順の番号（1 から。エフェクトが新しい火球を見分ける）。
    uint32_t serial = 0;
    // 空に現れた tick と、着弾までの F。
    uint64_t bornTick = 0;
    int fallFrames = 1;
    // 空に現れた所（着弾する所の上、ボスの側へ傾けた所）と着弾する所（床の高さ）。
    HIKARI::GameProjectFloat3 from{};
    HIKARI::GameProjectFloat3 to{};
};

// 小さい火球の着弾の輪と一緒に、放射の火を外へ伸ばして塗っている所 1 つ（Boss.fireRainSpread の時、着弾ごと）。
struct BossFireSpread {
    bool active = false;
    // 輪（斬撃の枠の id）と、着弾した所（床の高さ）。
    uint64_t ringId = 0;
    HIKARI::GameProjectFloat3 center{};
    // 塗り終えた半径・塗る最大の半径 (m) と、1 本目の線の向き (rad)。
    float radius = 0.0f;
    float max = 0.0f;
    float yaw = 0.0f;
};

// 設定ではなく、炎爆の型のいまの様子を持つ（設定の項目は BossComponent.h の fireOrb*・fireRain*）。規則（BossFireOrb）が
// 固定 tick ごとに書き、見た目（エフェクト）は読むだけ。保存しない。
struct BossFireOrbState {
    BossFireOrbStage stage = BossFireOrbStage::None;
    // いまの技がこの火の玉を出しているか（前の炎爆の火の玉がまだ降っている間に始めた炎爆では偽）。
    bool casting = false;
    // 技を始めてからの F：火の玉が生まれる F（1 つ目の当たりの窓の始め）、空へ放つ F、叩き落とす F（2 つ目の窓の中の
    // fireOrbThrowShare の所。振り下ろす腕に合わせて、空の火の玉そのものが落ち始める）。
    int bornFrame = 0;
    int launchFrame = 0;
    int throwFrame = 0;
    // 育ち（0〜1。生まれた時 0、放つ時 1）と、いまの火の玉の半径 (m)。
    float grow = 0.0f;
    float radius = 0.0f;
    // いまの火の玉の中心（世界。掲げている間は左手の上、放った後は空へ上る線の上、落ちている間は落ちる線の上）。
    HIKARI::GameProjectFloat3 position{};
    // 向きを止めたか（叩き落とす「追尾を止める F」前。止めた後に転がれば、火の玉そのものの着弾の所から外れられる）。
    bool locked = false;

    // ---- 空へ放った後（tick で進める。技の F は見ない）
    // 放った tick と所（左手の上）、上りきる所、上る F（上りきったら見えなくなる）。放った回数（エフェクトが増えたのを
    // 見て、放つ光を出す）。
    uint64_t launchTick = 0;
    HIKARI::GameProjectFloat3 launchFrom{};
    HIKARI::GameProjectFloat3 anchor{};
    int riseFrames = 1;
    uint32_t launchCount = 0;
    // 放った時のプレイヤーの足元（小さい火球の狙いの基準）と、散らす向きの始め (rad)。
    HIKARI::GameProjectFloat3 rainAim{};
    float rainYaw = 0.0f;
    // 小さい火球：出す数・出した数・当たった数・次に出す tick・通し番号。
    int rainCount = 0;
    int rainSpawned = 0;
    int rainHits = 0;
    uint64_t nextBallTick = 0;
    uint32_t ballSerial = 0;
    std::array<BossFireRainBall, kBossFireRainCapacity> balls{};
    // 火の玉そのものを叩き落とす予定の tick（技が打ち切られても、この tick に落ち始める）。
    uint64_t plungeTick = 0;
    // 落ち始めたか・着弾したか（着弾したら火の玉は消え、残りの小さい火球が降りきるまで Rain のまま）。
    bool plunging = false;
    bool landed = false;
    // 落ち始めた所（着弾する所の上、ボスの側へ傾けた所）・着弾する所（床の高さ）・落ち始めた tick・落ちる F。
    HIKARI::GameProjectFloat3 from{};
    HIKARI::GameProjectFloat3 to{};
    uint64_t throwTick = 0;
    int flightFrames = 1;

    // 当てた時の吹っ飛びの距離と、残す火を読む技の行と一撃。
    int move = -1;
    int strike = 0;
    // 火の玉そのものが最後に着弾した所と tick、着弾した回数（技をまたいで増え続ける）。
    HIKARI::GameProjectFloat3 landPoint{};
    uint64_t landTick = 0;
    uint32_t landCount = 0;
    // 着弾の輪（斬撃の枠の id。0 は無い）と、放射の火を塗り終えた半径 (m)。輪と一緒に外へ広げて塗る。
    uint64_t ringId = 0;
    float spreadRadius = 0.0f;
    float spreadMax = 0.0f;
    float spreadYaw = 0.0f;
    bool spreading = false;
    // 小さい火球の着弾ごとの、輪と放射の火。
    std::array<BossFireSpread, kBossFireRainCapacity> rainSpreads{};
    // 放った時の場の燃えている面積 (m²。記録用：広げ終えた時と比べる)。
    float burningBefore = 0.0f;
};

} // namespace Project_TD2_2
