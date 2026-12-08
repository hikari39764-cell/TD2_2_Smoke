#pragma once

#include <string>

#include "../Common/SessionMemory.h"

namespace Project_TD2_2 {

// 戦いの時計（タイムアタックの計測）の規則。秒は Play の覚え書き（SessionMemory）に形態ごとに持ち、場面を読み直しても
// 残す。進めるのは戦いの流れ（FlowSystem）：戦っている間だけ、演出・ポーズの間は止める。
namespace BattleClock {
inline constexpr int kStages = 3;
// 戦いが始まった時（Flow が Fighting に入った tick）：clockFromStage から後の形態の秒を 0 に戻し、次は全部から
// にしておく。
void Begin(SessionMemory& memory);
// stage（1〜3）の形態の秒を seconds だけ進める。
void Advance(SessionMemory& memory, int stage, float seconds);
// 全部の形態の秒の合計。
float Total(const SessionMemory& memory);
// 「12:34.56」（1 時間を超えたら「1:02:03.45」）。100 分の 1 秒は切り捨てる。
std::string Format(float seconds);
} // namespace BattleClock

} // namespace Project_TD2_2
