#pragma once

#include "SerpentComponent.h"

namespace Project_TD2_2 {

// 大蛇がひょうたんへ吸い込まれる動き。始めた時の体の線を覚え、口の前に渦の道をつないで、体をその線の上で尾の先から
// 口へ滑らせる（頭は外を向いたまま、もがきながら引きずられる）。口を過ぎた分の体は無くなり、頭が口へ届いたら終わる。
// 世界（物理・入力・見た目）を知らない。
namespace SerpentAbsorb {

// 吸い込みの場所を先に決める（動きは変えない）：見た目が、そこへ流体の域を出して、体の煙を満たし始める。
void Prepare(Serpent& serpent, HIKARI::GameProjectFloat3 mouth, HIKARI::GameProjectFloat3 axis);
// 吸い込みを始める：mouth は口の位置、axis は口から外へ向く向き（どちらも世界）。今の背骨から道を作る。
void Begin(Serpent& serpent, HIKARI::GameProjectFloat3 mouth, HIKARI::GameProjectFloat3 axis);
// 1 tick：体を口の方へ滑らせ、背骨を置き直す。
void Step(Serpent& serpent, float dt);
// 頭まで入りきった。
bool Done(const Serpent& serpent);

} // namespace SerpentAbsorb
} // namespace Project_TD2_2
