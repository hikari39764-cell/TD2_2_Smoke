#pragma once

#include <cstddef>
#include <cstdio>

#include "HIKARI/Project/ProjectLog.h"

// 確かめ用の記録（ログ）を、printf の書式で 1 行書く。
// 行の中身（出来事の名前と key=value）は Tools/Verify/verify.py が数えて整理の前後を比べるので、書式を変える時は
// verify.py の読み方も見る。
namespace Project_TD2_2::GameLog {

// 1 行の上限（バイト）。超えた分は切れる。
inline constexpr std::size_t kMaxLine = 1024;

template <std::size_t Capacity, typename... Args>
void WriteBounded(HIKARI::GameProjectLogLevel level, const char* category, const char* format, Args... args) {
    char line[Capacity]{};
    std::snprintf(line, sizeof(line), format, args...);
    HIKARI::WriteProjectLog(level, category, line);
}

template <std::size_t Capacity, typename... Args>
void InfoBounded(const char* category, const char* format, Args... args) {
    WriteBounded<Capacity>(HIKARI::GameProjectLogLevel::Info, category, format, args...);
}

template <std::size_t Capacity, typename... Args>
void WarnBounded(const char* category, const char* format, Args... args) {
    WriteBounded<Capacity>(HIKARI::GameProjectLogLevel::Warning, category, format, args...);
}

template <typename... Args>
void Write(HIKARI::GameProjectLogLevel level, const char* category, const char* format, Args... args) {
    WriteBounded<kMaxLine>(level, category, format, args...);
}

template <typename... Args>
void Info(const char* category, const char* format, Args... args) {
    Write(HIKARI::GameProjectLogLevel::Info, category, format, args...);
}

template <typename... Args>
void Warn(const char* category, const char* format, Args... args) {
    Write(HIKARI::GameProjectLogLevel::Warning, category, format, args...);
}

} // namespace Project_TD2_2::GameLog
