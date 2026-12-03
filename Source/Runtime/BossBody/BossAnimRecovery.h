#pragma once

#include <cstdint>
#include <string_view>

#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2 {

struct Boss;
struct BossAnimBodyState;

// 技のクリップの層を外してから待機の姿へ戻すまで（骨格の体）。技の規則（後隙の長さ・次の技を出す時）は変えず、
// 見た目だけを受け持つ。
namespace BossAnimRecovery {

// 技のクリップが無くなった最初のフレーム：技を最後まで流し切った時、模型に収めのクリップ（技のクリップ名＋
// Boss::animBodyRecoverSuffix）があれば下の層で流して層をすぐ外す（収めの 0 帧は技の最後の帧と同じ姿）。
// 無い・途中で打ち切られた時は、層をいまの姿のまま animBodyReturnSeconds でなめらかに下ろす。
void Begin(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings, BossAnimBodyState& state);
// 毎フレーム、技のクリップが無い間：Begin で始めた層の下ろしを進める。
void StepRelease(const HIKARI::AnimationView& animation, uint64_t handle, std::string_view maskRoot,
                 BossAnimBodyState& state, float seconds);
// 毎フレーム、層を置いた後：収めのクリップの終わりで待機へ混ぜて戻す。技・演出の層が全身を覆ったら、見えない間に
// 下の層を待機へ替える（その技の後に収めが無ければ、下の層が待機でないと戻る先が違う）。
void StepBase(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings, BossAnimBodyState& state,
              float seconds);
// 新しい技の層を置く前：下ろしている途中の層をやめる（層は 1 つなので、新しいクリップで置き直すと消える）。
void CancelRelease(BossAnimBodyState& state);
// 下ろしている途中の層を、いまの重みから seconds で下ろし切る（受けの動きへ入る時。今の長さより長くはしない）。
void Hasten(BossAnimBodyState& state, float seconds);
// 収め・下ろしの途中の状態を捨てる（骨格の体を止める・隠す時）。
void Reset(BossAnimBodyState& state);

} // namespace BossAnimRecovery

} // namespace Project_TD2_2
