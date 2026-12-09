#include "GourdSystem.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/ActionViews.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "../Common/GameSound.h"
#include "../Player/PlayerRules.h"
#include "GourdAbsorbField.h"
#include "GourdAbsorbVisuals.h"
#include "GourdPlayerLookup.h"
#include "GourdRules.h"

namespace Project_TD2_2 {
namespace {

using GourdPlayerLookup::WithPlayer;

using VectorMath::Difference;
using VectorMath::Normalize;
using Vec3 = HIKARI::GameProjectFloat3;
// 外形の基準は正式シーンのメッシュ契約。
constexpr float kMeshHeight = 0.5f;
constexpr float kMeshRadius = 0.18f;
// 吸えている速さをならす時間 (秒)。GPU の読み取りは 1〜3 フレーム遅れるので、そのままでは演出がちらつく。
constexpr float kIntakeSmoothSeconds = 0.2f;

using GameSession::IsPlaying;

// カメラの正面（水平）を out に書く。読めなければ false（out は変えない）。
bool CameraForward(HIKARI::WorldView& world, const Gourd& gourd, Vec3& out) {
    HIKARI::GameProjectCameraPose pose{};
    if (world.GetCamera().GetControlPose(pose)) {
        out = PlayerRules::FlatNormalize(Difference(pose.target, pose.eye), out);
        return true;
    }
    const auto camera = HIKARI::Extend::ObjectOf(gourd.camera);
    HIKARI::GameProjectTransform transform{};
    if (camera.IsValid() && camera.GetWorldTransform(transform)) {
        const auto q = transform.rotation;
        out = PlayerRules::FlatNormalize({2.0f * (q.x * q.z + q.w * q.y), 0.0f, 1.0f - 2.0f * (q.x * q.x + q.y * q.y)},
                                         out);
        return true;
    }
    return false;
}

// 後隙が 0 F なら、吸い終わった F から動ける（後隙の段階を 1 F も挟まない）。
void FinishAbsorb(Gourd& gourd) {
    GourdRules::EnterAbsorbPhase(gourd,
                                 gourd.absorbRecoveryFrames > 0 ? GourdAbsorbPhase::Recovery : GourdAbsorbPhase::Idle);
}

// 固定 tick ごとに一度だけ進める。構え → 吸う → 後隙。どの段階も動作ロックは掛けず、歩きを遅くするだけにする
// （ロックするとローリングで打ち切れない）。ローリング・被弾などで通常の姿勢でなくなったら、後隙なしで打ち切る。
void StepAbsorb(Gourd& gourd) {
    // 筋斗雲に乗ったまま吸える（第 3 段階の追跡戦の間だけ、大蛇の規則が開ける）。
    const bool rideOpen = gourd.rideAbsorbTicks > 0;
    gourd.rideAbsorbTicks = std::max(0, gourd.rideAbsorbTicks - 1);
    gourd.serpentMistTicks = std::max(0, gourd.serpentMistTicks - 1);
    gourd.playerValid = WithPlayer(gourd, [&](HIKARI::ObjectView, Player& player) {
        // ローリングの移動が終わった後なら、吸い込み（押し続け・先行入力）でローリングの残りを打ち切って構えへ移る。
        if (gourd.enabled && gourd.absorbPhase == GourdAbsorbPhase::Idle && GourdRules::WantsAbsorb(gourd))
            PlayerRules::TryEndRollForAction(player);
        const bool riding = rideOpen && PlayerRules::IsRiding(player);
        // 演出の間（ボスの登場）は使えない。
        const bool usable = gourd.enabled && PlayerRules::IsAlive(player) &&
                            (PlayerRules::GetState(player) == PlayerState::Normal || riding) &&
                            !PlayerRules::IsCinematicHeld(player);
        if (!usable)
            GourdRules::EnterAbsorbPhase(gourd, GourdAbsorbPhase::Idle);
        switch (gourd.absorbPhase) {
        case GourdAbsorbPhase::Idle:
            // 砲撃の後隙などの動作ロック中は始めない。先行入力が残っていれば、ロックが明けた F に始まる。
            if (usable && GourdRules::WantsAbsorb(gourd) && (riding || PlayerRules::CanStartAction(player))) {
                gourd.absorbBuffer = 0;
                GourdRules::EnterAbsorbPhase(gourd, gourd.absorbWindupFrames > 0 ? GourdAbsorbPhase::Windup
                                                                                 : GourdAbsorbPhase::Absorbing);
            }
            break;
        case GourdAbsorbPhase::Windup:
            // 軽く押しただけでも最低の長さは吸うので、離していても吸う段階へ進む。
            if (++gourd.absorbPhaseFrames >= gourd.absorbWindupFrames) {
                if (gourd.absorbHeld || gourd.absorbMinFrames > 0)
                    GourdRules::EnterAbsorbPhase(gourd, GourdAbsorbPhase::Absorbing);
                else
                    FinishAbsorb(gourd);
            }
            break;
        case GourdAbsorbPhase::Absorbing:
            // 増やした後の値は、前の F までに吸った F 数（入った F から数える）。
            // 最低の長さを吸い終えて、離していれば止める。
            if (++gourd.absorbPhaseFrames >= gourd.absorbMinFrames && !gourd.absorbHeld)
                FinishAbsorb(gourd);
            break;
        case GourdAbsorbPhase::Recovery:
            if (++gourd.absorbPhaseFrames >= gourd.absorbRecoveryFrames)
                GourdRules::EnterAbsorbPhase(gourd, GourdAbsorbPhase::Idle);
            break;
        }
        // 乗っている間の向きと速さは筋斗雲が決める（歩きの倍率と向きの差し替えは出さない）。
        if (gourd.absorbPhase != GourdAbsorbPhase::Idle && !riding) {
            // 歩きは遅くなるが、入力した方向へ向きは変えられる。吸う向きはこの向きについて行く。
            PlayerRules::SetMovementSpeedScale(player, gourd.absorbMoveScale);
            PlayerRules::SetTurnOverride(player, gourd.absorbTurnSpeed);
        }
        if (GourdRules::IsAbsorbCommitted(gourd))
            PlayerRules::BlockHeal(player);
    });
    if (!gourd.playerValid)
        GourdRules::EnterAbsorbPhase(gourd, GourdAbsorbPhase::Idle);
    const bool wasAbsorbing = gourd.absorbing;
    gourd.absorbing = gourd.absorbPhase == GourdAbsorbPhase::Absorbing;
    // 吸い込みをやめた（吸っている所から抜けた）時に、栓をする音。
    if (wasAbsorbing && !gourd.absorbing)
        GameSound::Play(Se::GourdCork);
    // 砲撃（実行順が前）も同じ tick に先行入力を見るので、使い終わってから減らす。
    gourd.absorbBuffer = std::max(0, gourd.absorbBuffer - 1);
}

// 満杯で吸えない「入らない」の tick に、ヒョウタンを口の向きと逆へ小さく跳ねさせ、押し戻す噴きを始める
// （跳ねは同じ tick の StepRecoil が一歩目を進める。振動は GourdAbsorbVisuals が回数の差を見て出す）。
void StepBlocked(Gourd& gourd, float dt) {
    gourd.blockedPuffLeft = std::max(0, gourd.blockedPuffLeft - 1);
    if (!GourdRules::StepBlocked(gourd, dt))
        return;
    GourdRules::AddRecoil(gourd, VectorMath::Scale(gourd.aimDirection, -1.0f), gourd.blockedKickDistance,
                          gourd.blockedKickFrames);
    gourd.blockedPuffLeft = std::max(0, gourd.blockedPuffFrames);
}

void SpringAxis(float& value, float& velocity, float target, float frequency, float dt) {
    // 臨界減衰の解析解なので、描画のフレーム間隔が変わってもばねが発散しない。
    const float offset = value - target;
    const float impulse = (velocity + frequency * offset) * dt;
    const float decay = std::exp(-frequency * dt);
    value = target + (offset + impulse) * decay;
    velocity = (velocity - frequency * impulse) * decay;
}

void StepRecoil(Gourd& gourd, float dt) {
    if (gourd.recoilFramesLeft > 0) {
        gourd.recoilOffset.x += gourd.recoilPerFrame.x;
        gourd.recoilOffset.y += gourd.recoilPerFrame.y;
        gourd.recoilOffset.z += gourd.recoilPerFrame.z;
        --gourd.recoilFramesLeft;
        return;
    }
    // 押し戻す区間は固定 F。反動から元の位置へ戻す時は、追従と同じ臨界減衰を使う。
    SpringAxis(gourd.recoilOffset.x, gourd.recoilVelocity.x, 0.0f, gourd.followFrequency, dt);
    SpringAxis(gourd.recoilOffset.y, gourd.recoilVelocity.y, 0.0f, gourd.followFrequency, dt);
    SpringAxis(gourd.recoilOffset.z, gourd.recoilVelocity.z, 0.0f, gourd.followFrequency, dt);
}

Vec3 ShoulderPosition(const Gourd& gourd, Vec3 playerPosition, Vec3 facing) {
    const auto offset = gourd.shoulderOffset;
    return VectorMath::Add(playerPosition, GourdSystem::FromCarryAxes({offset.x, offset.y, offset.z}, facing));
}

// 体が持つ所（背中・両手の間）。
Vec3 CarryPosition(const Gourd& gourd, Vec3 playerPosition, Vec3 facing) {
    return VectorMath::Add(playerPosition, GourdSystem::FromCarryAxes(gourd.carryOffset, facing));
}

// 描画のヒョウタンの姿を物体へ渡す（口の向きを Y にし、外形の大きさと膨らみを掛ける）。
void ApplyDrawTransform(HIKARI::ObjectView object, Gourd& gourd) {
    HIKARI::GameProjectTransform transform{};
    float size = 1.0f;
    if (gourd.showFrames > 0) {
        // 演出が置いている間：位置・向き・大きさをそのまま使い、口の位置もそこから決める。
        size = gourd.showScale;
        gourd.drawPosition = gourd.showPosition;
        gourd.drawAimDirection = VectorMath::Rotate(gourd.showRotation, Vec3{0.0f, 1.0f, 0.0f});
        gourd.drawMouthPosition =
            VectorMath::Add(gourd.drawPosition, VectorMath::Scale(gourd.drawAimDirection, gourd.height * 0.5f * size));
        transform.rotation = gourd.showRotation;
    } else {
        transform.rotation = VectorMath::RotationFromYAxis(gourd.drawAimDirection);
    }
    transform.position = gourd.drawPosition;
    transform.scale = {gourd.radius / kMeshRadius * gourd.drawPulse * size, gourd.height / kMeshHeight * size,
                       gourd.radius / kMeshRadius * gourd.drawPulse * size};
    gourd.transformAccepted = object.SetWorldTransform(transform).Accepted();
}

// 体が持っている間は、口の向きを、体の持つ向き（carryAxis）から狙い（drawFreeAim）へ carryAim の割合だけ回した向きに
// する（背中に負っている間・抱えて休めている間は体の持つ向き、撃つ・吸う間は狙い。替わり目は続けて回る）。
void ApplyCarryAxis(Gourd& gourd, Vec3 facing) {
    if (!gourd.carryValid)
        return;
    const Vec3 carried = Normalize(GourdSystem::FromCarryAxes(gourd.carryAxis, facing), {0.0f, 1.0f, 0.0f});
    gourd.drawAimDirection = VectorMath::TurnToward(carried, gourd.drawFreeAim, gourd.carryAim);
    gourd.drawMouthPosition =
        VectorMath::Add(gourd.drawPosition, VectorMath::Scale(gourd.drawAimDirection, gourd.height * 0.5f));
}

// 吸い込みはプレイヤーの向き、通常時はロック先かカメラの正面へ向ける。
// 描画時だけ、砲撃の向きの指定を通常時の照準より優先する。
// 吸っている間の口は、体の向きの前（absorbAimDownDegrees だけ下）へ向ける。霧を集める足元の中心（sink）は口の向きと
// 別で、霧はそこから口へ持ち上がる。
void MouthPose(HIKARI::WorldView& world, const Gourd& gourd, const Player& player, Vec3 playerPosition, Vec3 position,
               Vec3 facing, Vec3 camera, const Vec3* aimOverride, Vec3& sink, Vec3& aim, Vec3& mouth) {
    const auto lockTarget = world.FindObject(PlayerRules::GetLockTarget(player));
    HIKARI::GameProjectTransform target{};
    const bool hasLock = lockTarget.IsValid() && lockTarget.GetWorldTransform(target);
    const bool absorbPose = gourd.absorbPhase != GourdAbsorbPhase::Idle;
    const Vec3 horizontal = absorbPose ? facing
                            : hasLock  ? PlayerRules::FlatNormalize(Difference(target.position, position), facing)
                                       : camera;
    sink = {position.x + horizontal.x * gourd.absorbForwardDistance, playerPosition.y + gourd.absorbHeightOffset,
            position.z + horizontal.z * gourd.absorbForwardDistance};
    const float down = gourd.absorbAimDownDegrees * VectorMath::kRadiansPerDegree;
    const Vec3 absorbAim{horizontal.x * std::cos(down), -std::sin(down), horizontal.z * std::cos(down)};
    aim = gourd.absorbing ? absorbAim
          : absorbPose    ? horizontal
          : aimOverride   ? *aimOverride
          : hasLock       ? Normalize(Difference(target.position, position), horizontal)
                          : horizontal;
    mouth = {position.x + aim.x * gourd.height * 0.5f, position.y + aim.y * gourd.height * 0.5f,
             position.z + aim.z * gourd.height * 0.5f};
}

void Follow(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, float dt, float alpha) {
    WithPlayer(gourd, [&](HIKARI::ObjectView playerObject, Player& player) {
        HIKARI::GameProjectTransform playerTransform{};
        if (!playerObject.GetWorldTransform(playerTransform))
            return;
        // 体が描かれる位置（tick の間の補間）を追う（tick ごとの段の位置を追うと、速く動く時にひょうたんががくつく）。
        playerTransform.position = PlayerRules::PresentedPosition(player, playerTransform.position, alpha);
        const auto facing = PlayerRules::GetFacing(player);
        // 体が持っている間（背中・両手の間）は、その所へばねなしで置く。
        const Vec3 desired = gourd.carryValid ? CarryPosition(gourd, playerTransform.position, facing)
                                              : ShoulderPosition(gourd, playerTransform.position, facing);
        const auto error = Difference(desired, gourd.followPosition);
        const float distanceSquared = error.x * error.x + error.y * error.y + error.z * error.z;
        if (gourd.carryValid || !gourd.poseInitialized ||
            distanceSquared > gourd.teleportDistance * gourd.teleportDistance) {
            gourd.followPosition = desired;
            gourd.followVelocity = {};
            gourd.poseInitialized = true;
        } else {
            SpringAxis(gourd.followPosition.x, gourd.followVelocity.x, desired.x, gourd.followFrequency, dt);
            SpringAxis(gourd.followPosition.y, gourd.followVelocity.y, desired.y, gourd.followFrequency, dt);
            SpringAxis(gourd.followPosition.z, gourd.followVelocity.z, desired.z, gourd.followFrequency, dt);
        }
        // 描画のヒョウタン（見た目と流体の注入だけ。規則の置き場所は StepRulePose）。
        gourd.drawPosition = {gourd.followPosition.x + gourd.recoilOffset.x,
                              gourd.followPosition.y + gourd.recoilOffset.y,
                              gourd.followPosition.z + gourd.recoilOffset.z};
        Vec3 camera = facing;
        if (!CameraForward(world, gourd, camera))
            camera = facing;
        const Vec3* aimOverride = gourd.aimOverridePending ? &gourd.aimOverrideDirection : nullptr;
        MouthPose(world, gourd, player, playerTransform.position, gourd.drawPosition, facing, camera, aimOverride,
                  gourd.drawSinkPosition, gourd.drawAimDirection, gourd.drawMouthPosition);
        // 撃つ・吸うが終わった後、口が体の決めた向きへ戻り切るまでは、終わった時の狙いを持ち続ける（終わった途端に
        // 狙いがカメラの正面へ切り替わって、戻る途中の口が跳ばないように）。
        const bool live = gourd.absorbPhase != GourdAbsorbPhase::Idle || aimOverride != nullptr;
        if (live || !gourd.carryValid || gourd.carryAim <= 0.0f)
            gourd.drawFreeAim = gourd.drawAimDirection;
        ApplyCarryAxis(gourd, facing);
        gourd.drawPulse = GourdAbsorbVisuals::ScalePulse(gourd, dt);
        ApplyDrawTransform(object, gourd);
    });
}

// 規則の口は固定 tick の確定位置を使う。描画の補間とばねの遅れは入れない。
void StepRulePose(HIKARI::WorldView& world, Gourd& gourd) {
    WithPlayer(gourd, [&](HIKARI::ObjectView playerObject, Player& player) {
        HIKARI::GameProjectTransform playerTransform{};
        if (!playerObject.GetWorldTransform(playerTransform))
            return;
        const auto facing = PlayerRules::GetFacing(player);
        gourd.position = VectorMath::Add(ShoulderPosition(gourd, playerTransform.position, facing), gourd.recoilOffset);
        const Vec3 camera = gourd.inputCameraForwardValid ? gourd.inputCameraForward : facing;
        MouthPose(world, gourd, player, playerTransform.position, gourd.position, facing, camera, nullptr,
                  gourd.sinkPosition, gourd.aimDirection, gourd.mouthPosition);
    });
}

void Trace(HIKARI::ObjectView object, const Gourd& gourd) {
    // ゲーム全体の値（Params）の読み戻し。部品の Update との順序で、現在値より 1 フレーム遅れることがある。
    const float varSmoke = HIKARI::Params::GetFloat(kGourdSmokeVariable, -1.0f);
    const float varCapacity = HIKARI::Params::GetFloat(kGourdCapacityVariable, -1.0f);
    const float varFireShot = HIKARI::Params::GetFloat(kGourdFireShotVariable, -1.0f);
    const bool varsRead = varSmoke >= 0.0f && varCapacity >= 0.0f && varFireShot >= 0.0f;
    GameLog::Info(
        "Gourd",
        "Trace tick=%llu frame=%llu object=%llu smoke=%.6f capacity=%.3f "
        "removedTotal=%.9f delta=%.9f "
        "absorbing=%d playerValid=%d position=(%.6f,%.6f,%.6f) "
        "sinkPosition=(%.6f,%.6f,%.6f) "
        "mouth=(%.6f,%.6f,%.6f) transformAccepted=%d submitAccepted=%d "
        "readAccepted=%d "
        "recoilOffset=(%.6f,%.6f,%.6f) recoilFramesLeft=%d fluidSubmissions=%u "
        "gatherStrength=%.3f intake=%.3f phase=%d phaseFrames=%d buffer=%d "
        "varsRead=%d varSmoke=%.3f varCapacity=%.3f fireShot=%.3f varFireShot=%.3f blocked=%d blockedSeconds=%.3f",
        static_cast<unsigned long long>(gourd.processedTick), static_cast<unsigned long long>(gourd.renderFrameCount),
        static_cast<unsigned long long>(object.GetSceneObjectId()), static_cast<double>(GourdRules::GetSmoke(gourd)),
        static_cast<double>(GourdRules::GetCapacity(gourd)), gourd.lastRemovedTotal, gourd.removedDelta,
        static_cast<int>(gourd.absorbing), static_cast<int>(gourd.playerValid), static_cast<double>(gourd.position.x),
        static_cast<double>(gourd.position.y), static_cast<double>(gourd.position.z),
        static_cast<double>(gourd.sinkPosition.x), static_cast<double>(gourd.sinkPosition.y),
        static_cast<double>(gourd.sinkPosition.z), static_cast<double>(gourd.mouthPosition.x),
        static_cast<double>(gourd.mouthPosition.y), static_cast<double>(gourd.mouthPosition.z),
        static_cast<int>(gourd.transformAccepted), static_cast<int>(gourd.fluidAccepted),
        static_cast<int>(gourd.readAccepted), static_cast<double>(gourd.recoilOffset.x),
        static_cast<double>(gourd.recoilOffset.y), static_cast<double>(gourd.recoilOffset.z), gourd.recoilFramesLeft,
        gourd.fluidSubmissions, static_cast<double>(gourd.gatherStrength), static_cast<double>(gourd.intakeRate),
        static_cast<int>(gourd.absorbPhase), gourd.absorbPhaseFrames, gourd.absorbBuffer, static_cast<int>(varsRead),
        static_cast<double>(varSmoke), static_cast<double>(varCapacity),
        static_cast<double>(GourdRules::GetFireShotSeconds(gourd)), static_cast<double>(varFireShot),
        static_cast<int>(GourdRules::IsBlocked(gourd)), static_cast<double>(gourd.blockedSeconds));
}

} // namespace

void GourdSystem::Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    HIKARI::GameProjectInputActionState input{};
    const bool valid = world.GetInput().GetAction("Gameplay.Absorb", input);
    // 先行入力は押した F の終わりにも 1 減るので、1 足して「押した後に覚えておく F 数」にする。
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        GourdRules::Initialize(gourd);
        gourd.absorbHeld = valid && input.down;
        if (valid && input.pressed)
            gourd.absorbBuffer = std::max(0, gourd.absorbBufferFrames) + 1;
        // カメラの正面は入力の基準：ここで覚え、固定 tick が使う。
        gourd.inputCameraForwardValid = CameraForward(world, gourd, gourd.inputCameraForward);
    });
}

void GourdSystem::PreFixedUpdate(HIKARI::WorldView&, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        gourd.processedTick = frame.fixedTickIndex;
        GourdRules::Initialize(gourd);
        // 前の描画のフレームで読み戻した霧の増えを、ここで煙に入れる。
        GourdRules::ApplyPendingSmoke(gourd);
        StepAbsorb(gourd);
        StepBlocked(gourd, frame.fixedDt);
        if (gourd.enabled && frame.fixedDt > 0.0f)
            StepRecoil(gourd, frame.fixedDt);
        GourdRules::StepFireShot(gourd, frame.fixedDt);
        GourdRules::StepSwallow(gourd);
    });
}

void GourdSystem::PostFixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    // この tick の終わりのプレイヤー（移動の後）に合わせて、規則のヒョウタンの置き場所を決める（次の tick の砲撃の口・
    // 同じ tick の後で動くボスの捕まえる口が読む）。
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        if (gourd.enabled && gourd.playerValid)
            StepRulePose(world, gourd);
    });
}

void GourdSystem::LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView object, Gourd& gourd) {
        // 演出の置き場所の残りを先に減らす（このフレームの後で、プレイヤーの見た目が持つ所を置き直す時も、同じ値を見る）。
        gourd.showFrames = std::max(0, gourd.showFrames - 1);
        if (gourd.enabled && gourd.playerValid)
            Follow(world, object, gourd, std::max(0.0f, frame.gameDt), frame.fixedInterpolationAlpha);
        gourd.aimOverridePending = false;
        GourdAbsorbVisuals::Update(world, object, gourd, frame);
    });
}

void GourdSystem::PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView object, Gourd& gourd) {
        // 口元の吸入・口の上の回収・扇の中で消した霧を足して、煙に数える（どれも累計値）。
        double total = 0.0;
        gourd.readAccepted = GourdAbsorbField::ReadRemoved(world, object, gourd, total);
        // 入力を放した後に届く煙の増分も回収する。容量を超えても次に読む累計の基準は更新する。
        if (gourd.readAccepted)
            GourdRules::ReceiveRemovedSmoke(gourd, total);
        else
            gourd.removedDelta = 0.0;
        if (frame.gameDt > 0.0f) {
            const float rate =
                static_cast<float>(gourd.removedDelta) * GourdRules::GetSmokePerVolume(gourd) / frame.gameDt;
            gourd.intakeRate += (rate - gourd.intakeRate) * VectorMath::ExpFollow(frame.gameDt, kIntakeSmoothSeconds);
        }
        gourd.fluidAccepted = true;
        gourd.fluidSubmissions = 0;
        if (gourd.absorbing && gourd.poseInitialized)
            GourdAbsorbField::Submit(world, object, gourd, gourd.absorbSeconds);
        if (GourdRules::IsSwallowing(gourd) && gourd.poseInitialized)
            GourdAbsorbField::SubmitSwallow(world, object, gourd);
        if (gourd.blockedPuffLeft > 0 && gourd.poseInitialized)
            GourdAbsorbField::SubmitPushBack(world, object, gourd);
        ++gourd.renderFrameCount;
        if (TraceInterval::Due(gourd.traceEveryFrames, gourd.renderFrameCount))
            Trace(object, gourd);
    });
}

HIKARI::GameProjectFloat3 GourdSystem::ToCarryAxes(HIKARI::GameProjectFloat3 delta, HIKARI::GameProjectFloat3 facing) {
    const Vec3 right = VectorMath::FlatLeft(facing);
    return {delta.x * right.x + delta.z * right.z, delta.y, delta.x * facing.x + delta.z * facing.z};
}

HIKARI::GameProjectFloat3 GourdSystem::FromCarryAxes(HIKARI::GameProjectFloat3 local,
                                                     HIKARI::GameProjectFloat3 facing) {
    const Vec3 right = VectorMath::FlatLeft(facing);
    return {right.x * local.x + facing.x * local.z, local.y, right.z * local.x + facing.z * local.z};
}

void GourdSystem::PlaceCarried(HIKARI::ObjectView object, Gourd& gourd, HIKARI::GameProjectFloat3 playerPosition,
                               HIKARI::GameProjectFloat3 facing) {
    if (!gourd.carryValid || !gourd.poseInitialized)
        return;
    const Vec3 at = VectorMath::Add(CarryPosition(gourd, playerPosition, facing), gourd.recoilOffset);
    // 吸い込みの落とし所は、置き直した分だけ水平に動かす（高さは床からの値なので変えない）。
    const Vec3 moved = Difference(at, gourd.drawPosition);
    gourd.drawSinkPosition = {gourd.drawSinkPosition.x + moved.x, gourd.drawSinkPosition.y,
                              gourd.drawSinkPosition.z + moved.z};
    gourd.drawPosition = at;
    gourd.followPosition = Difference(at, gourd.recoilOffset);
    gourd.drawMouthPosition = VectorMath::Add(at, VectorMath::Scale(gourd.drawAimDirection, gourd.height * 0.5f));
    ApplyCarryAxis(gourd, facing);
    ApplyDrawTransform(object, gourd);
}

void GourdSystem::OnWorldDetached(HIKARI::WorldView& world) {
    ComponentLookup::ForEachGame<Gourd>(
        [&](HIKARI::ObjectView, Gourd& gourd) { GourdAbsorbVisuals::Stop(world, gourd); });
}

} // namespace Project_TD2_2
