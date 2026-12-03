#pragma once

#include "BossFrame.h"

namespace Project_TD2_2 {

// 炎爆の型の規則：前隙はしゃがんで左手から地面の火を集め、1 つ目の当たりの窓の始めに左手の上に火の玉が生まれ、
// 掲げている間に育つ。叩き落とす fireRainLeadFrames F 前に火の玉を空へ放ち（上って見えなくなる）、小さい火球が順に、
// 空からプレイヤーの周りへ降る（ボスの側へ傾いた線で落ちる。現れた後は追わない）。2 つ目の当たりの窓の
// fireOrbThrowShare の所（振り下ろす腕）で、火の玉そのものが同じ傾きで落ちて来て、着弾で爆ぜて（吹っ飛び・燃え移り）、
// そこから霞の輪の作りの火の輪が広がる。
// ボスは叩き落とす「追尾を止める F」前までプレイヤーへ向き直る。場の火は表の「残す火」（池＝着弾した所、輪＝広がり
// きった所、放射＝輪と一緒に外へ伸びる線）。地面に範囲の印は出さない。様子は boss.fireOrb（エフェクトが読む）。
class BossFireOrb final {
public:
    // 技を始めた tick（実行器の Start の終わり）：炎爆の型なら、生まれる F・放つ F・叩き落とす F を決めて集め始める。
    static void Begin(Boss& boss, const BossMove& move);
    // 技の 1 tick（状態の F を進めた後、前隙・攻撃中・後隙の処理より先）：育てる・放つ・向き直る・止める・叩き落とす。
    static void Step(BossFrame& frame, const BossMove& move);
    // 別の技を始める・打ち切る・待機へ戻る時：放つ前なら火の玉は消える（放った後は、そのまま降りきる）。
    static void Stop(Boss& boss);
    // 固定 tick ごと（状態を進めた後）：空の火の玉と降っている火球を進めて着弾させ、放射の火を輪と一緒に広げる。
    static void Fly(BossFrame& frame);
    // 場面を離れる時。
    static void Clear(Boss& boss);

    // 見た目が描画フレームの間を補うための、規則と同じ道筋。frames は、放って・落ち始めて・現れてからの F（小数）。
    // 空へ放った火の玉が、上りきるまで。
    static HIKARI::GameProjectFloat3 RisePoint(const BossFireOrbState& state, float frames);
    // 火の玉そのものが、空から着弾する所へ落ちるまで。
    static HIKARI::GameProjectFloat3 PlungePoint(const BossFireOrbState& state, float frames);
    // 小さい火球が、空から着弾する所へ落ちるまで。
    static HIKARI::GameProjectFloat3 BallPoint(const BossFireRainBall& ball, float frames);
};

} // namespace Project_TD2_2
