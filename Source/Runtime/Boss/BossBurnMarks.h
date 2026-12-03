#pragma once

#include <string_view>

#include "BossFrame.h"

namespace Project_TD2_2 {

// 技が地面に残す火：表の「残す火」「火の幅 m」「火の秒数」の読み方と、どの一撃が・いつ・どこへ塗るか。
// 塗るのは燃える地面の入口（BurnField）。一撃の番号 strike は 0 から数える（表の「:N」は 1 から）。
class BossBurnMarks final {
public:
    // 「線/池」「交差:2」「輪@フェーズ2」のような列を読み、move.burnMarks へ入れる。読めない項目は行の警告にして
    // 入れない。
    // 一撃の数（move.hitCount）を確かめるので、行の区間を読み終えてから呼ぶ。
    static void Read(std::string_view shapes, std::string_view widths, std::string_view seconds, BossMove& move);
    // 一撃 strike に、フェーズ phase で付く shape の火。無ければ nullptr。
    static const BossBurnMark* Find(const BossMove& move, BossBurnShape shape, int strike, int phase);
    // 一撃 strike が、フェーズ phase で何かの火を残すか。
    static bool StrikeLeaves(const BossMove& move, int strike, int phase);
    // いまのフェーズが、全部の攻撃を火にするフェーズか（boss.allFireFromPhase）。地面に塗る火は変えない。
    static bool AllFire(const Boss& boss);
    // 技を始めた：どれかの一撃がいまのフェーズで火を残すなら（または AllFire なら）、技の間ずっと剣が燃えている
    // （boss.bladeLit）。
    static void LightBlade(Boss& boss, const BossMove& move);
    // 斬撃・ナイフ・回し蹴りの輪を出した：火の刃か（wave.fire）と、線・輪の塗る幅と秒数を入れる。
    static void ArmWave(const Boss& boss, const BossMove& move, BossWave& wave);
    // 一撃を放った（剣を振り抜いた・ナイフを投げた・輪を出した）：交差と池を塗る。
    static void Released(BossFrame& frame, const BossMove& move, int strike);
    // 瞬間突進の瞬間移動を終えた：突進の始まりから終わりまでの床に跡を塗る。
    static void DashLanded(BossFrame& frame, const BossMove& move);
    // 貫通の型が from から to まで駆けた tick：その間の床に跡を塗る（通った所から順に燃える）。
    static void PierceMoved(BossFrame& frame, const BossMove& move, HIKARI::GameProjectFloat3 from,
                            HIKARI::GameProjectFloat3 to);
    // 貫通の型が駆け終えた：塗った跡（駆けた始まり from から止まった所 to まで）を 1 行の記録に出す。
    static void PierceLanded(const Boss& boss, const BossMove& move, HIKARI::GameProjectFloat3 from,
                             HIKARI::GameProjectFloat3 to);
    // 炎爆の火の玉が center に着弾した：池を塗る（strike は投げた一撃）。輪は RingEnded、放射は OrbSpread。
    static void OrbLanded(BossFrame& frame, const BossMove& move, int strike, HIKARI::GameProjectFloat3 center);
    // 炎爆の着弾の輪が fromRadius から toRadius まで広がった：放射の線をその間だけ塗る（yaw はボス→着弾の向き）。
    static void OrbSpread(BossFrame& frame, const BossMove& move, int strike, HIKARI::GameProjectFloat3 center,
                          float fromRadius, float toRadius, float yaw);
    // 輪（回し蹴りの霞の輪・炎爆の火の輪）が広がりきった：その半径に帯を塗る（wave.burnWidth が 0 なら塗らない）。
    static void RingEnded(BossFrame& frame, const BossMove& move, const BossWave& wave);
    // 「交差」を待っている斬撃が、狙った所へ届いた・当たった・飛びきった時：そこで爆ぜて、X の火を塗る。
    static void WaveLanded(BossFrame& frame, const BossMove& move, BossWave& wave);
};

} // namespace Project_TD2_2
