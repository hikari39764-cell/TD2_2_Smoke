#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

#include "HIKARI/Project/ProjectDataView.h"

// Data/ の表（CSV）を読む時の、文字の受け口と 1 行の数の読み取り。
namespace Project_TD2_2::ProjectDataText {

// 読んだ表の文字をそのまま持つ受け口。ok は読めたか。
class TextSink final : public HIKARI::IProjectDataTextSink {
public:
    void Receive(const HIKARI::ProjectDataReadResult& result, std::string_view utf8Text) override {
        ok = result.Succeeded();
        text.assign(utf8Text.data(), utf8Text.size());
    }
    bool ok = false;
    std::string text;
};

// 1 行の count 個の数（コンマ区切り）。数でない行（見出し）・足りない行は false。
inline bool ParseRow(std::string_view line, float* values, size_t count) {
    const std::string row(line);
    const char* cursor = row.c_str();
    for (size_t i = 0; i < count; ++i) {
        char* end = nullptr;
        values[i] = std::strtof(cursor, &end);
        if (end == cursor || !std::isfinite(values[i]))
            return false;
        cursor = end;
        while (*cursor == ',' || *cursor == ' ' || *cursor == '\t')
            ++cursor;
    }
    return true;
}

} // namespace Project_TD2_2::ProjectDataText
