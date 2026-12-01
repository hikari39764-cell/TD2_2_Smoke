#pragma once

// 規則を進める固定の tick（FixedUpdate）。F と書く長さは、この 1 tick（1/60 秒）を数えたもの。
namespace Project_TD2_2::FixedTick {

inline constexpr float kPerSecond = 60.0f;

inline constexpr float Seconds(int frames) { return static_cast<float>(frames) / kPerSecond; }

} // namespace Project_TD2_2::FixedTick
