#pragma once

#include "HIKARI/Extend/World.h"
#include "../Common/ComponentLookup.h"
#include "../Player/Player.h"
#include "GourdComponent.h"

namespace Project_TD2_2::GourdPlayerLookup {

// ヒョウタンが追うプレイヤーに callback(ObjectView, Player&) を呼ぶ。呼べたら true。
// 参照はコールバックの中だけで使い、持ち越さない。
template <class Callback>
bool WithPlayer(const Gourd& gourd, Callback&& callback) {
    const auto playerObject = HIKARI::Extend::ObjectOf(gourd.player);
    if (!playerObject.IsValid())
        return false;
    bool found = false;
    ComponentLookup::ForEachOnObject<Player>(playerObject, [&](HIKARI::ObjectView object, Player& player) {
        found = true;
        callback(object, player);
    });
    return found;
}

} // namespace Project_TD2_2::GourdPlayerLookup
