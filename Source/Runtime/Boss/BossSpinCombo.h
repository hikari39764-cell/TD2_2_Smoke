#pragma once

#include "BossFrame.h"

namespace Project_TD2_2 {

// 回転連撃の型の規則：その場で構え（歩み寄らない）、前隙の間はプレイヤーへ向き、1 刀目の当たりの窓が始まる
// 「追尾を止める F」前で向きを止める（転がる時機で避けられる）。あとはクリップの中の回りだけで斬る（既定では
// 刀と刀の間に向き直らず、ねじらない。spinTurnRate・spinAimTwistMax を上げると刀ごとに合わせ直す）。
// 技の時計は、前隙をゆっくり（振り上げの前兆。spinWindupRate）、長い間を速く（spinLongGapRate）流す。
// 最後の当たりの窓の終わりから spinPlantLeadFrames F 前に、刀を地面に刺したとして、場の火の引爆
// （BossDetonation）を始める。様子は boss.spinCombo（エフェクトが読む）。
class BossSpinCombo final {
public:
    // 技を始めた tick（実行器の Start の終わり）：回転連撃の型なら、刺す F を決める。
    static void Begin(Boss& boss, const BossMove& move);
    // 技の時計を 1 tick 進める F（回転連撃の型の間だけ。前隙・長い間の区切りは跳び越さない）。
    static int Advance(Boss& boss, const BossMove& move);
    // 時計の、まだ F に満たない端数と、この tick の速さ（描画のフレームの補間に使う。型の外は 0・1）。
    static float ClockFraction(const Boss& boss);
    static float ClockRate(const Boss& boss);
    // 回転連撃の型の様子を畳む（刺した所・回数は残す）。別の技を始める・打ち切る・待機へ戻る時に呼ぶ。
    static void Stop(Boss& boss);
    // 技の 1 tick（状態の F を進めた後、前隙・攻撃中・後隙の処理より先）：向きを止める・刺す。
    static void Step(BossFrame& frame, const BossMove& move);
    // 攻撃中が終わった tick：ねじっていた体の向きを向きへ移す（刺した刀が、後隙にねじりを戻す分だけ回らない）。
    static void Settle(Boss& boss, const BossMove& move);
};

} // namespace Project_TD2_2
