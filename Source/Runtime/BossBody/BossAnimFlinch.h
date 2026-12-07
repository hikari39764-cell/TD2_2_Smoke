#pragma once

#include <cstdint>

#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2 {

struct Boss;
struct BossBody;
struct BossAnimBodyState;

// 当たりの揺れ（骨格の体。見た目だけ）：弾が当たるたびに、背骨と頭の骨へ、押された向きへ倒れてばねで戻る回転を足す。
// クリップの上に足すので、技の途中でも出る（技は打ち切らない・時刻も当たりも変えない）。技の途中は小さくする。
// 続けて当たると重なるが、上限で止める。体勢が崩れた時の大きな受け（クリップ）は BossAnimHitReact。
namespace BossAnimFlinch {

// 毎フレーム、技の層と担いだ刀の偏移を済ませた後。seconds は実時間（止めの間も戻り続ける）。
void Step(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& boss, const BossBody& look,
          BossAnimBodyState& state, float seconds);

// 足した回転を外す（体を隠す・作り直す時）。
void Clear(const HIKARI::AnimationView& animation, uint64_t handle, const BossBody& look, BossAnimBodyState& state);

} // namespace BossAnimFlinch

} // namespace Project_TD2_2
