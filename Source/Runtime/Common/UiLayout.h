#pragma once

#include <string_view>

namespace Project_TD2_2::UiLayout {

// スプライトを置く基準の画面。実際の画面の大きさはエンジンが吸収する。
inline constexpr float kReferenceWidth = 1920.0f;
inline constexpr float kReferenceHeight = 1080.0f;
// 背景と印は、エンジンが生成する白い画像に色を付けて描く。
inline constexpr std::string_view kSolidTexture = "generated://solid/ffffffff";

} // namespace Project_TD2_2::UiLayout
