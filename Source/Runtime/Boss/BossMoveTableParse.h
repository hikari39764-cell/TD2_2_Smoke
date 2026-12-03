#pragma once

#include <optional>
#include <string_view>

#include "BossMoveTable.h"

namespace Project_TD2_2::BossMoveTableParse {

std::optional<BossStrikeDirection> DirectionOf(std::string_view body);

} // namespace Project_TD2_2::BossMoveTableParse
