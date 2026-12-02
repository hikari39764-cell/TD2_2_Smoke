#pragma once

#include "BossFrame.h"

namespace Project_TD2_2 {

// 回転連撃の型の規則：クリップの中で回りながら斬るので、刀ごとに向きを決め直す。刀と刀の間はプレイヤーへ
// 向き直り（spinTurnRate。回る分は狙いのずれの表のねじりで合わせる）、当たりの窓が始まる「追尾を止める F」前で
// 向きを止める（転がる時機で避けられる）。最後の当たりの窓の終わりから spinPlantLeadFrames F 前に、刀を地面に
// 刺したとして、場の火の引爆（BossDetonation）を始める。様子は boss.spinCombo（エフェクトが読む）。
class BossSpinCombo final {
public:
    // 技を始めた tick（実行器の Start の終わり）：回転連撃の型なら、刺す F を決める。
    static void Begin(Boss& boss, const BossMove& move);
    // 回転連撃の型の様子を畳む（刺した所・回数は残す）。別の技を始める・打ち切る・待機へ戻る時に呼ぶ。
    static void Stop(Boss& boss);
    // 技の 1 tick（状態の F を進めた後、前隙・攻撃中・後隙の処理より先）：向きを止める・刺す。
    static void Step(BossFrame& frame, const BossMove& move);
    // 攻撃中が終わった tick：ねじっていた体の向きを向きへ移す（刺した刀が、後隙にねじりを戻す分だけ回らない）。
    static void Settle(Boss& boss, const BossMove& move);
};

} // namespace Project_TD2_2
