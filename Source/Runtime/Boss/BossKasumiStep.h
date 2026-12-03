#pragma once

#include <string_view>

#include "BossFrame.h"

namespace Project_TD2_2 {

// 霞歩（横っ飛び）の規則：行き先の決め方（戦場の縁・燃えている地面・プレイヤーの近くを避ける、弾の線から離れる側）、
// 攻撃中に弧を描いて跳ぶ動き（後隙で高さを戻す）、弾をかわす霞歩の当たらない F と、続けてかわせる回数（使い切ると
// しばらくかわさない）。値はボスの項目 kasumiStep と技の表の行。避けながら斬る剣の技（表の「跳ぶ向き」がある行）も、
// 同じ決め方で前隙の始めに滑る。
class BossKasumiStep final {
public:
    // 表の「跳ぶ向き」「跳ぶ距離 m」「跳ぶ高さ m」を読む（霞歩の行と、避けながら斬る行）。読めない値は move.warnings へ。
    static void Read(std::string_view directions, std::string_view distance, std::string_view height, BossMove& move);
    // 技を始めた tick：向きと行き先を決める（霞歩と避けながら斬る技）。弾をかわすなら、続けてかわした回数に数える。
    static void Begin(BossFrame& frame, const BossMove& move);
    // 攻撃中の 1 tick（progress は攻撃中の進み 0〜1）と、後隙（着地した高さに戻す）。
    static void Act(BossFrame& frame, float progress);
    static void Post(Boss& boss);
    // 避けながら斬る技の前隙の 1 tick：始めから evadeStepFrames F の間に、決めた先へ弧を描いて滑る（向き直りは前隙のもの）。
    static void Sidestep(BossFrame& frame, const BossMove& move);
    // いま弾が当たらない（弾をかわす霞歩・避けながら斬る技の、跳び始めの kasumiStepGuardFrames F）。
    static bool Guarding(const Boss& boss);
    // 弾をかわせる（続けてかわせる回数を使い切った後の、かわさない間でない）。
    static bool CanDodge(const Boss& boss);
    // 霞歩・避けながら斬る行をいま出せるか（かわさない間は様子見の霞歩も出さない設定なら、出せない）。ほかの行は true。
    static bool Allows(const Boss& boss, const BossMove& move);
    static const char* DirectionKey(BossStepDirection direction);
};

} // namespace Project_TD2_2
