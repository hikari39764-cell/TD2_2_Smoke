#pragma once

#include "BossFrame.h"

namespace Project_TD2_2 {

// 引爆：刀を地面に刺した所から、場の燃えている地面（升目 detonateClusterSize でまとめた団）へ、近い団から順に
// detonateSpeed m/秒で爆ぜていく。刺した所も 1 回爆ぜる。爆ぜた団の火は消える。爆発はプレイヤーを吹っ飛ばして
// 燃え移す（転がりの無敵で抜けられる）。予定は boss.detonation（エフェクトが読む）。
class BossDetonation final {
public:
    // 刺した tick：予定を作る（前の予定の残りは捨てる）。move・strike は、当てた時の吹っ飛びの距離を読む技の行と一撃。
    static void Schedule(BossFrame& frame, int move, int strike, HIKARI::GameProjectFloat3 plant);
    // 固定 tick ごと（状態を進めた後）：時刻の来た爆発を起こす。ボスが倒れたら残りを捨てる。
    static void Step(BossFrame& frame);
    // 予定を捨てる（場面を離れる時）。
    static void Clear(Boss& boss);
};

} // namespace Project_TD2_2
