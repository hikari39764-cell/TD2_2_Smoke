#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "HIKARI/Project/WorldView.h"
#include "BossBodyRig.h"
#include "../Boss/BossMath.h"

// 戦いの体と登場の役者は同じ模型を使う。節点や骨格を変える時は、効果の置き場所もここでそろえる。
namespace Project_TD2_2::BossBodyModel {

// 模型の全部の親の節点（隠す時はこの節点ごと隠す）と、姿の層を掛ける骨の根。
inline constexpr std::string_view kRootNode = "Boss_Rig";
inline constexpr std::string_view kSkeletonRoot = "Hips";
inline constexpr std::array<std::string_view, 7> kTassetNodes{"Kusazuri0", "Kusazuri1", "Kusazuri2", "Kusazuri3",
                                                              "Kusazuri4", "Kusazuri5", "Kusazuri6"};

// 骨の空間から、体に付く効果の置き場所の約束（BossBodyRig.h）への、変わらない変換。役者の模型を作る時に、骨の静止
// 姿勢と部品の置き場所から出した値。
struct SocketOffset {
    BossMath::Vec3 position;
    BossMath::Quat rotation;
};
// 兜の骨から兜の置き場所へ。刀の骨の空間から、+Z が剣先の置き場所の約束への回転。胴の骨から胴の置き場所へ。
inline constexpr SocketOffset kHelmOffset{{0.0f, 0.45625f, 0.05063f}, {0.104528f, 0.0f, 0.0f, 0.994522f}};
inline constexpr SocketOffset kSwordOffset{{0.0f, 0.0f, 0.0f}, {0.0f, 0.707107f, 0.707107f, 0.0f}};
inline constexpr SocketOffset kTorsoOffset{{0.0f, -0.30125f, 0.0675f}, {0.0f, 0.0f, 0.0f, 1.0f}};

// 骨 bone の所に offset を足した置き場所を placement に入れる（大きさ・長さはそのまま）。
inline void Attach(BossBodyPlacement& placement, const HIKARI::GameProjectTransform& bone, const SocketOffset& offset) {
    placement.position = BossMath::Add(bone.position, BossMath::Rotate(bone.rotation, offset.position));
    placement.rotation = BossMath::Multiply(bone.rotation, offset.rotation);
}

// 模型をまるごと隠す・見せる。節点ごとの頼みと根の頼みを重ねないよう、先にほかの頼みを全部外す。asked は最後に出した
// 頼み（-1 まだ出していない・0 隠した・1 見せた）で、同じ頼みは出さない。
inline void HideAll(HIKARI::ObjectView object, int8_t& asked, std::string_view root = kRootNode) {
    if (asked == 0)
        return;
    (void)object.GetModel().ClearAllNodeVisibility();
    if (object.GetModel().SetNodeVisibility(root, false).Succeeded())
        asked = 0;
}

inline void ShowAll(HIKARI::ObjectView object, int8_t& asked) {
    if (asked == 1)
        return;
    (void)object.GetModel().ClearAllNodeVisibility();
    asked = 1;
}

} // namespace Project_TD2_2::BossBodyModel
