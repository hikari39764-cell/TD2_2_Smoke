#include "BossMoveTable.h"
#include "BossCsv.h"

namespace Project_TD2_2 {
namespace {

constexpr int kTypeCount = static_cast<int>(BossMoveType::Count);
// 型の名前（表の「動きの型」列に表示名の代わりに書いてもよい）。
constexpr const char* kTypeKeys[kTypeCount] = {"dash",     "jump",       "slashR",  "slashL", "overhead",  "kick",
                                               "knife",    "string",     "slashH",  "slashV", "walkSide",  "walkIn",
                                               "backstep", "kasumiStep", "slashHR", "pierce", "spinCombo", "fireOrb"};

} // namespace

using namespace BossCsv;

const char* BossMoveTable::TypeKey(BossMoveType type) {
    const int index = static_cast<int>(type);
    return index >= 0 && index < kTypeCount ? kTypeKeys[index] : "";
}

bool BossMoveTable::LoadTypes(std::string_view csv, std::vector<std::string>& warnings) {
    const auto rows = ParseCsv(csv);
    if (rows.size() < 2) {
        warnings.push_back("動きの型の表に行がありません");
        return false;
    }
    int loaded = 0;
    for (size_t r = 1; r < rows.size(); ++r) {
        const Row& row = rows[r];
        auto cell = [&](size_t index) { return index < row.size() ? Trim(row[index]) : std::string(); };
        const std::string key = cell(0);
        int index = -1;
        for (int t = 0; t < kTypeCount; ++t) {
            if (key == kTypeKeys[t])
                index = t;
        }
        if (index < 0) {
            warnings.push_back("動きの型「" + key + "」は実行器が知らない型なので飛ばしました");
            continue;
        }
        BossTypeDefaults& type = types_[index];
        type.label = cell(1);
        type.pre = static_cast<int>(NumberOf(cell(2)).value_or(0.0));
        type.act = cell(3);
        type.post = static_cast<int>(NumberOf(cell(4)).value_or(0.0));
        type.size = static_cast<float>(NumberOf(cell(5)).value_or(0.0));
        type.speed = static_cast<float>(NumberOf(cell(7)).value_or(0.0));
        type.homing = static_cast<float>(NumberOf(cell(8)).value_or(0.0));
        type.step = static_cast<float>(NumberOf(cell(9)).value_or(0.0));
        type.loaded = true;
        ++loaded;
    }
    for (int t = 0; t < kTypeCount; ++t) {
        if (!types_[t].loaded)
            warnings.push_back(std::string("動きの型「") + kTypeKeys[t] + "」の既定値が表にありません（0 で動きます）");
    }
    return loaded > 0;
}

} // namespace Project_TD2_2
