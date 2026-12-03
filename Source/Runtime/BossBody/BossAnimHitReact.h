#pragma once

#include <cstdint>

#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2 {

struct Boss;
struct BossBody;
struct BossAnimBodyState;

// 受けの動き（骨格の体）：規則が気絶させた・体勢を崩した時に、受けのクリップ（BossBody::animHitClip）を下の層で
// 1 度流す。見た目だけで、気絶の長さ・受けるダメージなどの規則は変えない。流し終わりは収めのクリップと同じに
// BossAnimRecovery が待機へ混ぜて戻す（受けのクリップの終わりは待機の姿にそろえてある）。
namespace BossAnimHitReact {

// 毎フレーム、技の層を外した後・待機の流し直しの前。moveLayered：技・演出のクリップを上の層に重ねている（下の層で
// 流しても見えないので出さない）。
void Step(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& boss, const BossBody& look,
          BossAnimBodyState& state, bool moveLayered);

} // namespace BossAnimHitReact

} // namespace Project_TD2_2
