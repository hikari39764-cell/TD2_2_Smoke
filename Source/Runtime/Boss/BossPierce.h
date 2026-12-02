#pragma once

#include "BossFrame.h"

namespace Project_TD2_2 {

// 貫通の型（貫通攻撃・貫通攻撃2）の規則：クリップは姿だけなので、位置と向きをここで動かす。
// 構えの間はプレイヤーへ向き直り、技の表の「追尾を止める F」（技を始めてからの F）で、プレイヤーへの向きと、
// プレイヤーを越えて駆ける長さを決める。そこからクリップの水平の進みの曲線どおりに駆け、進みが止まる F で止まる。
// 体は、クリップの中で駆ける向き（体の正面から右へずれている）がプレイヤーへの向きに合うように回す（boss.spin）。
// 駆ける間はプレイヤーとぶつからず、体が触れたら一度だけ吹っ飛ばす。跡の火は表の「残す火」（跡）。
// 値はボスの項目 pierce* と技の表の行、様子は boss.pierce（エフェクトが読む）。
class BossPierce final {
public:
    // 技を始めた tick（実行器の Start の終わり）：貫通の型なら、向きを決める F・駆け終える F・駆ける向きを決める。
    static void Begin(Boss& boss, const BossMove& move);
    // 貫通の型の様子を畳む：回していた体の向きを boss.yaw へ移して下ろす。別の技を始める・打ち切る・待機へ戻る時に
    // 呼ぶ（貫通の型でなければ何もしない）。
    static void Stop(Boss& boss);
    // この tick に技の時計（状態の F）を進める F：駆ける間は pierceDashRate の倍で進め（端数は次の tick へ持ち越す）、
    // それ以外は 1。クリップは技の時計で流すので、姿・振り・当たりの窓・進みがそろって速くなる。
    static int Advance(Boss& boss);
    // 見た目がクリップを引く所の端数（F）と、次の tick までに進む速さ（倍。描画のフレームで F の間を補間する時に掛ける）。
    static float ClockFraction(const Boss& boss);
    static float ClockRate(const Boss& boss);
    // 技の 1 tick（状態の F を進めた後、前隙・攻撃中・後隙の処理より先：刀と斬撃をこの tick の位置で見る）。
    static void Step(BossFrame& frame, const BossMove& move);
    // 前隙にプレイヤーへ向き直る速さ（度/秒）：表の「振りの追尾 °/秒」、0 ならボスの preTurnRate。
    static float TurnRate(const Boss& boss, const BossMove& move);
    // いまプレイヤーの体とぶつからずに通り抜ける（駆けている間）。
    static bool PassesThrough(const Boss& boss);
    // 頼まれたコンボを、後隙（クリップの終わり）まで待たせる（貫通の型の技でコンボを頼まれている時）。
    static bool HoldsCombo(const Boss& boss);
};

} // namespace Project_TD2_2
