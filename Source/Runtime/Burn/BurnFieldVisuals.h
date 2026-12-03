#pragma once

#include "HIKARI/Project/WorldView.h"
#include "BurnFieldComponent.h"

namespace Project_TD2_2 {

// 炎上しているプレイヤーの、描画フレームの様子（BurnFieldSystem が Player から写す）。
struct BurnBody {
    bool found = false;
    // 体の中心（世界座標）。
    HIKARI::GameProjectFloat3 position{};
    // 炎上の残り秒数（0 は燃えていない）と、消えた回数・最後に消えた理由がローリングか吸い込みか（炎を散らす）。
    float remaining = 0.0f;
    uint32_t endings = 0;
    bool scatter = false;
};

class BurnFieldVisuals final {
public:
    // 燃えるセルを固定の升目にまとめ、場の火（Channel1）へ順番に燃料を入れる。
    // seconds はその描画フレームのゲーム時間。
    static void Render(HIKARI::WorldView& world, HIKARI::ObjectView object, BurnField& field, const BurnBody& body,
                       float seconds);
};

} // namespace Project_TD2_2
