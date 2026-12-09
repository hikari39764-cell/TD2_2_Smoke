#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace Project_TD2_2 {

// ランキングの 1 件（名前とクリアのタイム）。
struct RankingEntry {
    std::string name;
    float seconds = 0.0f;
};

// ランキングの記録。この PC の保存の枠 "ranking" に、タイムの速い順に上位 10 件まで残す。途中の形態からやり直した
// タイムも同じに載せる。
namespace RankingStore {
inline constexpr int kMaxEntries = 10;
inline constexpr int kMaxNameLength = 8;
// 残っている記録（速い順）。枠が無い・読めない時は空。
std::vector<RankingEntry> Load();
// seconds が上位に入るか（10 件に満たないか、10 位より速い）。
bool Qualifies(float seconds);
// 記録を足して保存し、入った順位（0 が 1 位）を返す。入らなければ -1。同じタイムは前からある記録を上にする。
int Insert(std::string_view name, float seconds);
} // namespace RankingStore

} // namespace Project_TD2_2
