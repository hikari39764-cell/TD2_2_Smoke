#include "BattleClock.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../Common/GameLog.h"

namespace Project_TD2_2 {

void BattleClock::Begin(SessionMemory& memory) {
    const int from = std::clamp(memory.clockFromStage, 1, kStages);
    for (int stage = from; stage <= kStages; ++stage)
        memory.stageSeconds[static_cast<size_t>(stage)] = 0.0f;
    memory.clockFromStage = 1;
    GameLog::InfoBounded<128>("Flow", "ClockBegin from=%d kept=%.2f", from, static_cast<double>(Total(memory)));
}

void BattleClock::Advance(SessionMemory& memory, int stage, float seconds) {
    if (stage < 1 || stage > kStages || !(seconds > 0.0f))
        return;
    memory.stageSeconds[static_cast<size_t>(stage)] += seconds;
}

float BattleClock::Total(const SessionMemory& memory) {
    float total = 0.0f;
    for (int stage = 1; stage <= kStages; ++stage)
        total += memory.stageSeconds[static_cast<size_t>(stage)];
    return total;
}

std::string BattleClock::Format(float seconds) {
    // 切り捨ての前にごく少し足す（保存した 9.900 が float で 9.8999… になり、09.89 と出ないように）。
    constexpr double kRoundingSlack = 1e-4;
    const long long centis =
        static_cast<long long>(std::floor(std::max(0.0, static_cast<double>(seconds)) * 100.0 + kRoundingSlack));
    const long long hours = centis / 360000;
    const long long minutes = centis / 6000 % 60;
    const long long secs = centis / 100 % 60;
    const long long rest = centis % 100;
    char text[32]{};
    if (hours > 0)
        std::snprintf(text, sizeof(text), "%lld:%02lld:%02lld.%02lld", hours, minutes, secs, rest);
    else
        std::snprintf(text, sizeof(text), "%02lld:%02lld.%02lld", minutes, secs, rest);
    return text;
}

} // namespace Project_TD2_2
