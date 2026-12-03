#pragma once

#include <cstdint>

#include "HIKARI/Project/ValueTypes.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2::GourdShotGround {

// from の真下の地面を探す。reach m 以内に届けば ground に地面の位置を入れて true。
// ignoredObject（撃った本人など）は当たりから除く。
bool Find(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 from, float reach, uint64_t ignoredObject,
          HIKARI::GameProjectFloat3& ground);

} // namespace Project_TD2_2::GourdShotGround
