#pragma once

#include "HIKARI/Project/WorldView.h"
#include "SerpentComponent.h"

namespace Project_TD2_2 {

// 演出の決まった道筋（Data/Final の表）。表の位置は舞台の空間（+Z が場の内、原点は崖の縁の足元）。
namespace SerpentPath {

// 道筋の上の 1 点（世界の位置と速度。m・m/秒）。
struct Sample {
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 velocity{};
};

// 表を読む（読み直す）。読めない・行が 2 つ未満の時は記録に書いて false（その場で回る輪で代える）。
bool Load(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick);
// Final.Erupt から seconds 秒の頭の所（世界）。行の間は直線でつなぎ、表の終わりの後は最後の向きと速さでまっすぐ
// 進む。表が無い時は、現れる所の上でその場の輪を回る。
Sample At(const Serpent& serpent, float seconds);
// 表の最後の行の時刻（表が無ければ 0）。
float EndSeconds(const Serpent& serpent);

} // namespace SerpentPath
} // namespace Project_TD2_2
