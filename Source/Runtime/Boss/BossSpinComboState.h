#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "HIKARI/Project/WorldView.h"
#include "../Burn/BurnMap.h"

namespace Project_TD2_2 {

// 回転連撃の刀の数の上限（刀ごとの時刻を持つ枠）。これより多い刀は時刻を記録しない（動きは同じ）。
inline constexpr size_t kBossSpinCutCapacity = 8;
// 引爆の爆発の枠（Boss の detonateMaxBlasts の上限）。
inline constexpr size_t kBossDetonationCapacity = 48;

// 設定ではなく、回転連撃の型のいまの様子を持つ（設定の項目は BossComponent.h の spin*）。規則（BossSpinCombo）が
// 固定 tick ごとに書き、見た目（エフェクト）は読むだけ。保存しない。
struct BossSpinComboState {
    // いまの技が回転連撃の型か（技を始めた tick に立て、別の技・打ち切り・待機で下ろす）。
    bool active = false;
    // いま狙っている刀（0 から。当たりの窓の間はその刀、刀と刀の間は次の刀）。全部振り終えたら刀の数。
    int cut = -1;
    // 技の時計：この tick の速さ（1 で元の速さ。前隙はゆっくり、長い間は速く）と、まだ F に満たない端数。
    float rate = 1.0f;
    float clock = 0.0f;
    // 刀ごとの、プレイヤーへ向き直り始めた tick（前の刀の窓が終わった tick。1 刀目は技を始めた tick）と、向きを
    // 止めた tick（当たりの窓が始まる「追尾を止める F」前。0 はまだ）。boss.tick の値。
    std::array<uint64_t, kBossSpinCutCapacity> turnTick{};
    std::array<uint64_t, kBossSpinCutCapacity> lockTick{};
    // 向きを止めた最後の刀（刀は順に進むので、ここまでの刀は止めてある。-1 はまだ）。
    int lockedThrough = -1;
    // 刀を地面に刺す、技を始めてからの F（最後の当たりの窓の終わりから spinPlantLeadFrames F 前）と、この技でもう
    // 刺したか。
    int plantFrame = 0;
    bool planted = false;
    // 最後に刺した所（地面の高さ）と tick、刺した回数（技をまたいで増え続ける。エフェクトは増えたのを見て、刺した
    // 瞬間の火柱を出す）。
    HIKARI::GameProjectFloat3 plantPoint{};
    uint64_t plantTick = 0;
    uint32_t plantCount = 0;
};

// 引爆の爆発 1 つの予定と結果。
struct BossDetonationBlast {
    // 爆ぜる tick（boss.tick の値）と、刺した tick からの秒。
    uint64_t tick = 0;
    float delaySeconds = 0.0f;
    // 爆ぜる所（燃えていたセルの重心。高さは床）、当たりの半径（detonateRadius ＋団の半径）、団の半径 (m)。
    HIKARI::GameProjectFloat3 center{};
    float radius = 0.0f;
    float clusterRadius = 0.0f;
    // 刺した所そのものの爆発（燃えている団ではない。予定の先頭）。
    bool plant = false;
    // 爆ぜた。プレイヤーが当たりの範囲にいたか（転がりの無敵で抜けても立つ）と、当たったか。
    bool done = false;
    bool reached = false;
    bool playerHit = false;
    // 燃えていた団（爆ぜた時に、この升目の火を消す）。刺した所の爆発では使わない。
    BurnCluster cluster;
};

// 引爆のいまの予定。刺した tick に BossDetonation が作り、技が終わっても全部爆ぜるまで固定 tick ごとに進める。
// 見た目は読むだけ。保存しない。
struct BossDetonationState {
    // 爆ぜていない予定が残っている。
    bool running = false;
    // 予定（爆ぜる tick の順。先頭は刺した所）と、その数（detonateMaxBlasts まで）、爆ぜた数。
    std::array<BossDetonationBlast, kBossDetonationCapacity> blasts{};
    int count = 0;
    int fired = 0;
    // 刺した tick と所。当てた時の吹っ飛びの距離を読む技の行と一撃。
    uint64_t startTick = 0;
    HIKARI::GameProjectFloat3 origin{};
    int move = -1;
    int strike = 0;
    // 予定を作った時に見つかった団の数（多すぎて捨てた分も含む。記録用）。
    int found = 0;
};

} // namespace Project_TD2_2
