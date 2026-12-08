#pragma once

#include <cstdint>

#include "HIKARI/Game.h"
#include "HudInput.h"

namespace Project_TD2_2 {

// 戦いの HUD の見本。Play の間、HUD を実際の値の代わりに、設計稿の状態の値で描く（戦わずに、絵の置き場所や動きを
// 確かめる）。受けた・満杯・足りない等の一瞬の動きは、repeatSeconds ごとに繰り返す。
struct HudPreview : HIKARI::Component {
    HIKARI_COMPONENT(HudPreview, "戦いの HUD の見本")
    NOTE("0 で実際の値に戻ります。1 ふだん（受けた直後の残り・ボスの数字）、2 火弾、3 炎上、4 ボスのフェーズ 2、"
         "5 満杯で吸おうとした、6 煙が足りずに撃てない、7 スタミナが足りずに撃てない、8 負け、9 勝ち。"
         "8・9 はやり直しの覆いへは沈みません（番号を変えると初めから）。")
    FIELD(int, state, 0, "見本の番号（0 は実際の値）", HIKARI::Range(0, 9))
    FIELD(float, repeatSeconds, 2.6f, "一瞬の動きを繰り返す間 (秒)", HIKARI::Range(0.5f, 20.0f), HIKARI::Step(0.1f))

    // 動いている間の状態（保存しない）。
    float clock = 0.0f;
    int stateBefore = 0;
    uint64_t dryFires = 0;
};

class HudPreviewRules final {
public:
    // 見本の番号が 0 でなければ、input を見本の値に置き換える（1 フレームに 1 回）。
    static void Apply(HudPreview& preview, HudInput& input);
};

} // namespace Project_TD2_2
