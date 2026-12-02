#pragma once

#include <array>

#include "BossBodyComponent.h"
#include "../Boss/BossComponent.h"

namespace Project_TD2_2 {

// 部品 1 つの置き場所（世界座標）。
struct BossBodyPlacement {
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectQuaternion rotation{};
    float scale = 1.0f;
};

// 体に付く効果（刀光・刀の霞・手の光・胴の火と煙・目・変わり目の火）を置く所の一式。体そのものは骨格の体
// （BossAnimBody）か登場の役者が描き、ここはその骨から置き場所を受け取る（BossAnimBody::ApplyPose・
// BossIntroVisuals::ApplyPose）。
struct BossBodyPose {
    BossBodyPlacement sword;
    BossBodyPlacement rightHand;
    BossBodyPlacement rightCuff;
    BossBodyPlacement leftHand;
    BossBodyPlacement leftCuff;
    // 刀身を、灼けた刀身（火の技・フェーズ 2）で出す。
    bool bladeHot = false;
    // 流体の刀身の炎が届いている所（刃の根元から剣先への割合 0〜1。1 で刃の全体。刀に火を移す演出が、移す間だけ書く）。
    float bladeFireReach = 1.0f;
    // 流体の刀身の炎の域を、燃やす前から開けておく（域を開くフレームは重いので、火を移す見せ場の前に済ませる）。
    bool bladeFireOpen = false;
    // 剣先の、地面からの高さ (m)。
    float swordTipClearance = 1000.0f;
    // 鎧：胴（胸当て）、兜（目の光も同じ置き場所）、肩当て（右・左）。
    BossBodyPlacement torso;
    BossBodyPlacement head;
    std::array<BossBodyPlacement, 2> sode;
    // 目の光を火の色で出す（フェーズ 2）。気絶・撃破の間は目の光を出さない。
    bool eyesFire = false;
    // 目の熱さ（0〜1：ふだんの色 → フェーズ 2 の色へ混ぜる。負は eyesFire のとおり。変わり目の演出が書く）。
    float eyesHeat = -1.0f;
    bool eyesLit = true;
    // 鎧を灼けた鎧で出す（フェーズ 2 の本体）。
    bool armorHot = false;
};

class BossBodyRig final {
public:
    // 骨が読めないフレームでも効果を出せるよう、体の物体を基準にした置き場所を用意する。
    static BossBodyPose Base(const Boss& boss, const BossBody& settings, const HIKARI::GameProjectTransform& body);
};

} // namespace Project_TD2_2
