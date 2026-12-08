#include "RankingStore.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "HIKARI/Game.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {

constexpr std::string_view kSlot = "ranking";

// 保存の形。項目に配列が無いので、記録は「名前:秒;名前:秒;…」の 1 つの文字列にする（名前は英大文字と数字だけ）。
struct RankingSave {
    HIKARI_DATA(RankingSave)
    FIELD(std::string, entries, {}, "記録（名前:秒 を ; でつないだもの。速い順）")
};

std::vector<RankingEntry> Parse(std::string_view text) {
    std::vector<RankingEntry> entries;
    while (!text.empty() && static_cast<int>(entries.size()) < RankingStore::kMaxEntries) {
        const size_t end = std::min(text.find(';'), text.size());
        const std::string_view one = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        const size_t colon = one.find(':');
        if (colon == std::string_view::npos || colon == 0)
            continue;
        const std::string number(one.substr(colon + 1));
        char* stop = nullptr;
        const float seconds = std::strtof(number.c_str(), &stop);
        if (stop == number.c_str() || !(seconds > 0.0f))
            continue;
        entries.push_back({std::string(one.substr(0, colon)), seconds});
    }
    std::stable_sort(entries.begin(), entries.end(),
                     [](const RankingEntry& a, const RankingEntry& b) { return a.seconds < b.seconds; });
    return entries;
}

std::string Join(const std::vector<RankingEntry>& entries) {
    std::string text;
    for (const RankingEntry& entry : entries) {
        char seconds[32];
        std::snprintf(seconds, sizeof(seconds), "%.3f", static_cast<double>(entry.seconds));
        if (!text.empty())
            text += ';';
        text += entry.name;
        text += ':';
        text += seconds;
    }
    return text;
}

} // namespace

namespace RankingStore {

std::vector<RankingEntry> Load() {
    RankingSave save;
    if (!HIKARI::Save::Exists(kSlot) || !HIKARI::Save::Read(kSlot, save))
        return {};
    return Parse(save.entries);
}

bool Qualifies(float seconds) {
    if (!(seconds > 0.0f))
        return false;
    const std::vector<RankingEntry> entries = Load();
    return static_cast<int>(entries.size()) < kMaxEntries || seconds < entries.back().seconds;
}

int Insert(std::string_view name, float seconds) {
    if (!(seconds > 0.0f) || name.empty())
        return -1;
    std::vector<RankingEntry> entries = Load();
    const auto at = std::upper_bound(entries.begin(), entries.end(), seconds,
                                     [](float value, const RankingEntry& entry) { return value < entry.seconds; });
    const int rank = static_cast<int>(at - entries.begin());
    if (rank >= kMaxEntries)
        return -1;
    entries.insert(at, {std::string(name.substr(0, kMaxNameLength)), seconds});
    if (static_cast<int>(entries.size()) > kMaxEntries)
        entries.resize(kMaxEntries);
    RankingSave save;
    save.entries = Join(entries);
    const bool saved = HIKARI::Save::Write(kSlot, save);
    GameLog::InfoBounded<128>("Ranking", "Insert rank=%d seconds=%.3f count=%d saved=%d", rank + 1,
                              static_cast<double>(seconds), static_cast<int>(entries.size()), saved ? 1 : 0);
    return rank;
}

} // namespace RankingStore

} // namespace Project_TD2_2
