#pragma once

#include <cstddef>
#include <cstdio>

#include "BossFrame.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2::BossMoveExecutorDetail {

inline const BossMove& CurrentMove(const Boss& boss) { return boss.table.GetMoves()[static_cast<size_t>(boss.move)]; }

inline int RemainingPreFrames(const Boss& boss, const BossMove& move) {
    return move.pre - boss.stateFrame + (boss.stateFrame <= boss.windupHoldAt ? boss.windupHold : 0);
}

inline void Log(const Boss& boss, const char* event, const char* extra = "") {
    const BossMove* move =
        boss.move >= 0 && static_cast<size_t>(boss.move) < boss.table.GetMoves().size() ? &CurrentMove(boss) : nullptr;
    GameLog::InfoBounded<384>("Boss", "%s tick=%llu move=%s chain=%d stateFrame=%d %s", event,
                              static_cast<unsigned long long>(boss.tick), move ? move->name.c_str() : "-", boss.chain,
                              boss.stateFrame, extra);
}

template <std::size_t Size, typename... Args>
void LogExtra(const Boss& boss, const char* event, const char* format, Args... args) {
    // 追記と行全体の上限は、ログの切れ方を維持するため個別に設ける。
    char extra[Size]{};
    std::snprintf(extra, sizeof(extra), format, args...);
    Log(boss, event, extra);
}

void UpdateAimFreeze(BossFrame& frame, const BossMove& move);

} // namespace Project_TD2_2::BossMoveExecutorDetail
