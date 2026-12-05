#pragma once

#include "HIKARI/Project/WorldView.h"
#include "../Gourd/GourdComponent.h"
#include "../Mount/CloudMountComponent.h"
#include "../Player/Player.h"

namespace Project_TD2_2 {

// 大蛇の規則が 1 tick の間だけ見るプレイヤー（体・筋斗雲・ひょうたん）。部品の指す先はその tick の中だけで使い、
// 持ち越さない。プレイヤーがいなければ player が nullptr。
struct SerpentPlayerView {
    HIKARI::GameProjectObjectHandle object{};
    Player* player = nullptr;
    CloudMount* mount = nullptr;
    Gourd* gourd = nullptr;
    // 体の中心（世界）と、前の tick からの動きで測った速度 (m/秒)。
    HIKARI::GameProjectFloat3 center{};
    HIKARI::GameProjectFloat3 velocity{};
    // 筋斗雲に乗っている（Ride）、ブーストしている。
    bool riding = false;
    bool boosting = false;
};

} // namespace Project_TD2_2
