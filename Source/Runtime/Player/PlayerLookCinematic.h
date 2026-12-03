#pragma once

#include <cstdint>

#include "HIKARI/Project/ActionViews.h"
#include "PlayerLook.h"

// プレイヤーの演出のクリップ：演出（第 3 段階の入りなど）が look.cinematicClip・cinematicNormalized を毎フレーム頼んで
// いる間、そのクリップのその時刻を全身（cinematicNode から先）に重ねる。頼みが止んだら cinematicBlendOut でふだんの
// 姿へ戻す。重ねは骨格に 1 つなので、重ねている間は上半身の重ね（撃つ・吸う・回復）を止める。
namespace Project_TD2_2::PlayerLookCinematic {

// このフレームの演出のクリップを重ねる。重ねたら true（呼ぶ側は上半身の重ねを止める）。
bool Step(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look);

} // namespace Project_TD2_2::PlayerLookCinematic
