#pragma once

#include "HIKARI/Project/WorldView.h"
#include "BurnFieldComponent.h"

namespace Project_TD2_2 {

// 他の機能から燃える地面を操作する入口。点と線分の高さは判定に使わない。
class BurnFieldAccess final {
public:
    static void PaintSegment(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 a, HIKARI::GameProjectFloat3 b,
                             float width, float seconds);
    static void PaintRing(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 center, float radius, float width,
                          float seconds);
    static void PaintDisc(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 center, float radius, float seconds);
    static bool IsBurning(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 point);
    // 燃えている面積 ÷ 闘技場の円の面積（π × arenaRadius²）。
    static float GetBurningFraction(HIKARI::WorldView& world);
    // 燃えている地面を一辺 clusterSize m の升目で団にまとめ、out へ capacity まで入れる（多ければ大きい団から。
    // BurnMap::GatherClusters）。見つかった団の数を返す。燃える地面が無ければ 0。
    static size_t GatherClusters(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 origin, float clusterSize,
                                 BurnCluster* out, size_t capacity);
    // 団の升目の中の火を消す。消した面積 (m²) を返す。
    static float ClearCluster(HIKARI::WorldView& world, const BurnCluster& cluster);
    // いま燃えている面積 (m²。記録用)。
    static float GetBurningArea(HIKARI::WorldView& world);
    // 見た目だけの塊を、場の火の域へ 1 つ出す（当たった所の火球・煙の塊）。火の格子や当たりは変えない。
    // 待ちがいっぱいなら捨てる。
    static void AddBlast(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 position, float radius,
                         BurnBlastKind kind);
    // 火の刃がプレイヤーに当たった所：position（体の中心）を、direction（水平の向き）へ突き抜ける炎を出す。
    // 見た目だけで、火の格子や当たりは変えない。scale は炎の太さと量の倍率（ナイフのような小さい当たり用）。
    static void AddJet(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 position,
                       HIKARI::GameProjectFloat3 direction, float scale);
};

} // namespace Project_TD2_2
