#include "BossTransform.h"

#include <algorithm>
#include <cmath>

#include "BossIntro.h"
#include "BossPhaseShift.h"
#include "BossMath.h"
#include "BossPose.h"
#include "../BossBody/BossBodyVisuals.h"
#include "../Final/FinalPhaseRules.h"

namespace Project_TD2_2 {
namespace {

using namespace BossMath;

// 撃破の後に体を縮める下限の倍率（0 にすると変換が潰れるので、見えない大きさで止める）。
constexpr float kVanishMinScale = 0.001f;
// 体のゆれの周期（rad/秒）。
constexpr float kBobRate = 2.1f;

} // namespace

// 体の物体の置き場所：足元の高さ（跳躍・浮遊）に浮遊のゆれを足し、向き（回し蹴りの体の回転を含む）だけで回す。
// 足が滑らないよう、身をかがめる動きや傾きは骨格のクリップに任せる。
void BossTransform::Apply(HIKARI::ObjectView object, Boss& boss, const BossIntro* intro, const BossPhaseShift* shift,
                          const FinalPhase* final) {
    const float bob = std::sin(boss.floatClock * kBobRate) * boss.floatBob;
    HIKARI::GameProjectTransform transform{};
    transform.rotation = YawRotation(BossPose::BodyYaw(boss));
    transform.position = {boss.ground.x, boss.ground.y + BossPose::RootHeight(boss) + bob + boss.bodyHalfHeight,
                          boss.ground.z};
    // 撃破の後は、待ってから体を縮めて見えなくする（撃破の演出は別に作る）。
    float vanish = 1.0f;
    if (boss.state == BossState::Dead && boss.stateFrame > boss.deadVanishDelayFrames) {
        const float progress = boss.deadVanishFrames > 0
                                   ? static_cast<float>(boss.stateFrame - boss.deadVanishDelayFrames) /
                                         static_cast<float>(boss.deadVanishFrames)
                                   : 1.0f;
        vanish = std::max(kVanishMinScale, 1.0f - progress);
    }
    transform.scale = {vanish, vanish, vanish};
    // 演出のカメラは物体に付くため、登場の前と間は浮遊の揺れを入れず、舞台に固定する。
    if (BossIntroRules::Pinned(intro))
        transform = BossIntroRules::StageTransform(boss, *intro);
    // フェーズの変わり目の演出の間も同じ（資産のカメラは骨格の体の物体に付き、骨格の体はこの物体の足元に置かれる）。
    if (BossPhaseShiftRules::Pinned(shift))
        transform = BossPhaseShiftRules::StageTransform(boss, *shift);
    // 第 3 段階の入りも同じ（舞台を決めた後ずっと。崖から落ちる分は規則の時計で足し、消えた後は見えない大きさ）。
    if (FinalPhaseRules::Pinned(final))
        transform = FinalPhaseRules::StageTransform(boss, *final);
    object.SetWorldTransform(transform);
    // 体は描画のフレームで、前の tick とこの tick の間を補間して置く。
    BossBodyVisuals::NoteTick(boss, transform.position);
}

} // namespace Project_TD2_2
