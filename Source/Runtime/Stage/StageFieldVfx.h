#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 場面にずっと置く大きな流体のエフェクト（場の霧・場の火）を、チュートリアルを終えた所か、プレイヤーが近づいた所から
// 出す。場面の始めから出すと、遠くでチュートリアルをしている間も流体の域の枠（画質の上限 8）と解算の予算を使い続け、
// 手前のひょうたんの煙が出せなくなる。一度出したら場面の終わりまで出し続ける（消えていたら出し直す）。
struct StageFieldVfx : HIKARI::Component {
    HIKARI_COMPONENT(StageFieldVfx, "場の常駐エフェクト")
    NOTE("場の霧・場の火のような、場面にずっと置く大きな流体のエフェクトを、チュートリアルを終えた所か、プレイヤーが"
         "近づいた所から出します（ボス戦から・やり直しは場面の始めから）。遠くにいる間は出さないので、流体の域の枠と"
         "解算の予算が手前のエフェクトへ回ります。出すのは付けた物体の位置・向きで、繰り返して出し続けます。")
    FIELD(HIKARI::VfxAsset, effect, {}, "出すエフェクト（空なら出さない）", HIKARI::Group("エフェクト"))
    FIELD(int, randomSeed, 0, "乱数の種（エフェクトの揺らぎ。同じ値なら毎回同じ）", HIKARI::Range(0, 100000))
    FIELD(float, startDistance, 90.0f,
          "プレイヤーが付けた物体から水平にこの距離 (m) より近づいたら出す（0 なら距離では出さない）",
          HIKARI::Range(0.0f, 1000.0f), HIKARI::Step(1.0f), HIKARI::Group("出す時"))
    FIELD(bool, startAfterTutorial, true, "チュートリアルを終えたら、プレイヤーの距離に関わらず出す")

    void OnStart() override;
    void Update(float dt) override;

    // 動いている間の状態（保存しない）。
    bool started = false;                          // 出す時が来た（この後は出し続ける）
    HIKARI::GameProjectVfxPlaybackHandle handle{}; // 出しているエフェクト
};

} // namespace Project_TD2_2
