#pragma once

#include <cstdint>

#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2 {

// 炎爆の火の玉の段階。
enum class BossFireOrbStage : uint8_t {
    // 火の玉が無い。
    None,
    // しゃがんで左手を地面に付け、地面から火を集めている（前隙）。
    Gather,
    // 左手の上に生まれ、掲げている間に育つ（1 つ目の当たりの窓の始めから、投げるまで）。
    Held,
    // 投げた：着弾する所へ弧を描いて落ちている（技が終わっても、打ち切られても落ちきる）。
    Flying
};

// 設定ではなく、炎爆の型のいまの様子を持つ（設定の項目は BossComponent.h の fireOrb*）。規則（BossFireOrb）が固定
// tick ごとに書き、見た目（エフェクト）は読むだけ。保存しない。
struct BossFireOrbState {
    BossFireOrbStage stage = BossFireOrbStage::None;
    // 技を始めてからの F：火の玉が生まれる F（1 つ目の当たりの窓の始め）と、投げる F（2 つ目の窓の中の
    // fireOrbThrowShare の所）。
    int bornFrame = 0;
    int throwFrame = 0;
    // 育ち（0〜1。生まれた時 0、投げる時 1）と、いまの火の玉の半径 (m)。
    float grow = 0.0f;
    float radius = 0.0f;
    // いまの火の玉の中心（世界。掲げている間は左手の上、落ちている間は弧の上）。
    HIKARI::GameProjectFloat3 position{};
    // 向きを止めたか（投げる fireOrbAimLockFrames F 前。止めた後に転がれば着弾の所から外れられる）。
    bool locked = false;
    // 投げた所・着弾する所（床の高さ）・投げた tick・落ちる F。
    HIKARI::GameProjectFloat3 from{};
    HIKARI::GameProjectFloat3 to{};
    uint64_t throwTick = 0;
    int flightFrames = 1;
    // 当てた時の吹っ飛びの距離と、残す火を読む技の行と一撃。
    int move = -1;
    int strike = 0;
    // 最後に着弾した所と tick、着弾した回数（技をまたいで増え続ける。エフェクトは増えたのを見て、着弾の爆発を出す）。
    HIKARI::GameProjectFloat3 landPoint{};
    uint64_t landTick = 0;
    uint32_t landCount = 0;
    // 着弾の輪（斬撃の枠の id。0 は無い）と、放射の火を塗り終えた半径 (m)。輪と一緒に外へ広げて塗る。
    uint64_t ringId = 0;
    float spreadRadius = 0.0f;
    float spreadMax = 0.0f;
    float spreadYaw = 0.0f;
    bool spreading = false;
    // 投げた時の場の燃えている面積 (m²。記録用：広げ終えた時と比べる)。
    float burningBefore = 0.0f;
};

} // namespace Project_TD2_2
