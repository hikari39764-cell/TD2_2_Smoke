#pragma once

#include "HIKARI/Project/WorldView.h"
#include "SerpentLookComponent.h"
#include "SerpentTypes.h"

namespace Project_TD2_2 {

// 追跡戦の霧の塊を、流体の煙で見せる。プレイヤーに付いて動く域（SerpentMistField）を置き、域の中にいる塊の所へ
// 黒い煙と、光る芯（熱い煙）を入れ続ける。煙は世界のその場に残るので、塊は尾を引く煙の玉になる。域は場の霧と同じ
// 通り道で受けるので、ひょうたんの吸い込みの力がそのまま届く（吸うと、塊の煙が口へ流れる）。
// 域の外（遠く）の塊は、今までどおり煙の管の塊（SerpentMistShape）で見せる。
class SerpentMistFluid final {
public:
    // フレームに 1 度（SerpentLookLate から）。owner は流体へ送る持ち主（見た目の部品の物体）。
    static void Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, const SerpentState* serpent, SerpentLook& look,
                     float dt);
    // position の塊を、流体の煙が受け持つ割合（0〜1。域の中ほど 1。域が無ければ 0）。
    static float Cover(const SerpentLook& look, HIKARI::GameProjectFloat3 position);
};

} // namespace Project_TD2_2
