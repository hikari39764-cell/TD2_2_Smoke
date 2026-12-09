#pragma once

#include <string_view>

namespace Project_TD2_2 {

// ゲーム全体の値（Params）の ID。ProjectSettings/runtime_bindings.json の宣言と同じ名前・型（Float）にする。
inline constexpr std::string_view kBossHealthVariable = "Boss.Health";
inline constexpr std::string_view kBossMaxHealthVariable = "Boss.MaxHealth";
// HP の条を出すか（1＝出す、0＝出さない。登場の演出の間は見得まで 0）。
inline constexpr std::string_view kBossBarShownVariable = "Boss.BarShown";
// 登場の演出の間は 1（HUD がプレイヤーの条を引っ込める）。
inline constexpr std::string_view kBossCinematicVariable = "Boss.Cinematic";
// ボスの名前を出すか（1＝出す。登場の演出で大剣を抜いた後から、演技が済むまで）。
inline constexpr std::string_view kBossNameShownVariable = "Boss.NameShown";
// いまのフェーズ（1 か 2。Int）と、そのフェーズ（HP の条）に入ってからの秒（Float）。HUD が条の色と、2 本目が満ちて
// 戻る見せ方に使う。Boss.Health・Boss.MaxHealth はいまの条の値。
inline constexpr std::string_view kBossPhaseVariable = "Boss.Phase";
inline constexpr std::string_view kBossPhaseSecondsVariable = "Boss.PhaseSeconds";

} // namespace Project_TD2_2
