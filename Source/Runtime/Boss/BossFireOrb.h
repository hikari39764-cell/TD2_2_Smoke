#pragma once

#include "BossFrame.h"

namespace Project_TD2_2 {

// 炎爆の型の規則：前隙はしゃがんで左手から地面の火を集め、1 つ目の当たりの窓の始めに左手の上に火の玉が生まれ、
// 掲げている間に育つ。その間はプレイヤーへ向き直り、投げる fireOrbAimLockFrames F 前に向きと着弾する所を止める。
// 2 つ目の当たりの窓の fireOrbThrowShare の所で投げ、火の玉は弧を描いて着弾する所へ落ち、着弾で爆ぜて
// （吹っ飛び・燃え移り）、そこから霞の輪の作りの火の輪が広がる。場の火は表の「残す火」（池＝着弾した所、輪＝広がり
// きった所、放射＝輪と一緒に外へ伸びる線）。様子は boss.fireOrb（エフェクトが読む）。
class BossFireOrb final {
public:
    // 技を始めた tick（実行器の Start の終わり）：炎爆の型なら、生まれる F と投げる F を決めて集め始める。
    static void Begin(Boss& boss, const BossMove& move);
    // 技の 1 tick（状態の F を進めた後、前隙・攻撃中・後隙の処理より先）：育てる・向き直る・止める・投げる。
    static void Step(BossFrame& frame, const BossMove& move);
    // 別の技を始める・打ち切る・待機へ戻る時：投げる前なら火の玉は消える（落ちている火の玉はそのまま落ちる）。
    static void Stop(Boss& boss);
    // 固定 tick ごと（状態を進めた後）：落ちている火の玉を進めて着弾させ、放射の火を輪と一緒に広げる。
    static void Fly(BossFrame& frame);
    // 場面を離れる時。
    static void Clear(Boss& boss);
};

} // namespace Project_TD2_2
