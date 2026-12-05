#pragma once

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2::StageRules {

// 点が箱の中にあるか。箱は位置・向き・大きさ（各辺の長さ）の変換で、大きさ 1 の時に一辺 1 m。
bool IsInsideBox(const HIKARI::GameProjectTransform& box, HIKARI::GameProjectFloat3 point);

// 霧の濃さの割合（0〜1）。渡り終えてから coverSeconds 秒で滑らかに 1 へ。coverSeconds が 0 なら始めから 1。
float CoverAmount(float coverTime, float coverSeconds);

} // namespace Project_TD2_2::StageRules
