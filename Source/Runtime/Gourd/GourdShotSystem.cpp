#include "GourdShotSystem.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/ActionViews.h"
#include "../Combat/Damageable.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/ShotTargets.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "../Common/GameSound.h"
#include "../Player/PlayerRules.h"
#include "GourdPlayerLookup.h"
#include "GourdRules.h"
#include "GourdShotFogReturn.h"
#include "GourdShotGround.h"
#include "GourdShotRules.h"
#include "GourdShotVisuals.h"

namespace Project_TD2_2 {
namespace {

using ComponentLookup::ForEachOnObject;
using GourdPlayerLookup::WithPlayer;

using VectorMath::Add;
using VectorMath::Difference;
using VectorMath::Normalize;
using VectorMath::Scale;
using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::kPi;

using GameSession::IsPlaying;

// shotObject に付いたヒョウタンと、それが追うプレイヤーに callback(gourd, プレイヤーの物体, player) を呼ぶ。
template <class Callback>
bool WithShooter(HIKARI::ObjectView shotObject, Callback&& callback) {
    bool found = false;
    ForEachOnObject<Gourd>(shotObject, [&](HIKARI::ObjectView, Gourd& gourd) {
        const bool called =
            WithPlayer(gourd, [&](HIKARI::ObjectView object, Player& player) { callback(gourd, object, player); });
        found = found || called;
    });
    return found;
}

float SmokePerVolume(HIKARI::ObjectView shotObject) {
    float value = 0.0f;
    ForEachOnObject<Gourd>(shotObject,
                           [&](HIKARI::ObjectView, Gourd& gourd) { value = GourdRules::GetSmokePerVolume(gourd); });
    return value;
}

// ロック中のカメラと同じ点（胸のあたり。霧へ沈んだボスなど、対象の原点からずらした点も同じ規則）。
// 規則は PlayerRules::LockAimPoint が持つ。
Vec3 LockPoint(const HIKARI::GameProjectTransform& target, const Player& player) {
    return PlayerRules::LockAimPoint(player, target.position);
}

// ロックしていない時の照準補助。カメラの正面（水平）から aimAssistDegrees 以内・aimAssistRange 以内の
// ロック候補のうち、いちばん正面に近い相手の LockPoint を返す。候補が無ければ false。
bool AssistPoint(HIKARI::WorldView& world, const GourdShot& shot, const Gourd& gourd, const Player& player,
                 Vec3 cameraForward, Vec3& outPoint) {
    const float flat = std::hypot(cameraForward.x, cameraForward.z);
    if (shot.aimAssistDegrees <= 0.0f || shot.aimAssistRange <= 0.0f || flat <= 0.0f)
        return false;
    const Vec3 forward{cameraForward.x / flat, 0.0f, cameraForward.z / flat};
    float bestDot = std::cos(std::min(shot.aimAssistDegrees, 90.0f) * kPi / 180.0f);
    bool found = false;
    auto consider = [&](HIKARI::ObjectView candidate) {
        HIKARI::GameProjectTransform transform{};
        if (!candidate.IsValid() || !candidate.GetWorldTransform(transform))
            return;
        const Vec3 offset{transform.position.x - gourd.position.x, 0.0f, transform.position.z - gourd.position.z};
        const float distance = std::hypot(offset.x, offset.z);
        if (distance <= 0.0f || distance > shot.aimAssistRange)
            return;
        const float dot = (offset.x * forward.x + offset.z * forward.z) / distance;
        if (dot < bestDot)
            return;
        bestDot = dot;
        outPoint = LockPoint(transform, player);
        found = true;
    };
    // 候補はボスの側だけが知っているので、ボスが毎 tick 渡す候補（BossLockTarget）を見る。
    // 渡されていない（ボスがいない・まだ最初の tick）間は、ロック対象の設定だけを見る。
    const size_t count = PlayerRules::GetLockCandidateCount(player);
    for (size_t i = 0; i < count; ++i)
        consider(world.FindObject(PlayerRules::GetLockCandidate(player, i)));
    if (count == 0)
        consider(world.FindObject(PlayerRules::GetLockCandidateTarget(player)));
    return found;
}

// 狙った相手（目覚めた弾が追う的）：物体と、その物体の位置から狙う点へのずれ。
struct AimTarget {
    HIKARI::GameProjectObjectHandle object{};
    Vec3 offset{};
};

// 目覚めた砲撃の、ロックしていない時の狙い：ロックできる相手のうち、カメラの正面（水平）にいちばん近い相手。向きと距離の
// 限りは無い（構えの間に体がそちらへ振り向く）。候補が無ければ false。
bool AwakenedPoint(HIKARI::WorldView& world, const Gourd& gourd, const Player& player, Vec3 cameraForward,
                   Vec3& outPoint, AimTarget& outTarget) {
    const float flat = std::hypot(cameraForward.x, cameraForward.z);
    const Vec3 forward = flat > 0.0f ? Vec3{cameraForward.x / flat, 0.0f, cameraForward.z / flat} : Vec3{0.0f, 0.0f, 1.0f};
    float bestDot = -2.0f;
    bool found = false;
    auto consider = [&](HIKARI::GameProjectObjectHandle handle) {
        const HIKARI::ObjectView candidate = world.FindObject(handle);
        HIKARI::GameProjectTransform transform{};
        if (!candidate.IsValid() || !candidate.GetWorldTransform(transform))
            return;
        const Vec3 offset{transform.position.x - gourd.position.x, 0.0f, transform.position.z - gourd.position.z};
        const float distance = std::hypot(offset.x, offset.z);
        const float dot = distance > 0.0f ? (offset.x * forward.x + offset.z * forward.z) / distance : 1.0f;
        if (dot <= bestDot)
            return;
        bestDot = dot;
        outPoint = LockPoint(transform, player);
        outTarget.object = handle;
        outTarget.offset = Difference(outPoint, transform.position);
        found = true;
    };
    const size_t count = PlayerRules::GetLockCandidateCount(player);
    for (size_t i = 0; i < count; ++i)
        consider(PlayerRules::GetLockCandidate(player, i));
    if (count == 0)
        consider(PlayerRules::GetLockCandidateTarget(player));
    return found;
}

// ロックオン中は対象へ。ロックしていない時は照準補助の相手へ、いなければカメラの正面（画面の中央）へ撃つ。
// カメラは上から見下ろすので、正面へ撃つ時の下向きは aimMinVertical までにして足元へ撃ち込まないようにする。
// outTarget には、狙った相手を入れる（ロックの対象か、目覚めた砲撃が選んだ相手。いなければ空のまま）。
Vec3 Aim(HIKARI::WorldView& world, const GourdShot& shot, const Gourd& gourd, const Player& player,
         AimTarget* outTarget = nullptr) {
    const auto fallback = PlayerRules::FlatNormalize(PlayerRules::GetFacing(player));
    const HIKARI::GameProjectObjectHandle locked = PlayerRules::GetLockTarget(player);
    const auto target = world.FindObject(locked);
    HIKARI::GameProjectTransform transform{};
    if (target.IsValid() && target.GetWorldTransform(transform)) {
        const Vec3 point = LockPoint(transform, player);
        if (outTarget != nullptr)
            *outTarget = {locked, Difference(point, transform.position)};
        return Normalize(Difference(point, gourd.position), fallback);
    }
    HIKARI::GameProjectCameraPose pose{};
    if (!world.GetCamera().GetControlPose(pose))
        return fallback;
    Vec3 forward = Normalize(Difference(pose.target, pose.eye), fallback);
    if (GourdShotRules::IsAwakened(shot)) {
        Vec3 point{};
        AimTarget chosen{};
        if (AwakenedPoint(world, gourd, player, forward, point, chosen)) {
            if (outTarget != nullptr)
                *outTarget = chosen;
            return Normalize(Difference(point, gourd.position), fallback);
        }
    }
    Vec3 assisted{};
    if (AssistPoint(world, shot, gourd, player, forward, assisted))
        return Normalize(Difference(assisted, gourd.position), fallback);
    forward.y = std::max(forward.y, std::clamp(shot.aimMinVertical, -1.0f, 1.0f));
    return Normalize(forward, fallback);
}

bool IsTracing(const GourdShot& shot) { return shot.traceEveryFrames > 0; }

void LogPhase(const GourdShot& shot, const char* event) {
    if (!IsTracing(shot))
        return;
    GameLog::InfoBounded<384>(
        "GourdShot",
        "%s tick=%llu phase=%d beginTick=%llu nextFireTick=%llu lastShotTick=%llu recoveryEnd=%llu "
        "shots=%llu",
        event, static_cast<unsigned long long>(shot.processedTick), static_cast<int>(shot.phase),
        static_cast<unsigned long long>(shot.beginTick), static_cast<unsigned long long>(shot.nextFireTick),
        static_cast<unsigned long long>(shot.lastShotTick), static_cast<unsigned long long>(shot.recoveryEndTick),
        static_cast<unsigned long long>(shot.shotsFired));
}

bool IsProjectileSlotFree(const GourdProjectile& projectile) {
    return !projectile.active && !projectile.waitingForVisualUpdate;
}

GourdShotBlock BlockedReason(const GourdShot& shot, const Gourd& gourd, const Player& player) {
    if (shot.staminaCost > 0.0f && PlayerRules::GetStamina(player) <= 0.0f)
        return GourdShotBlock::NoStamina;
    const float smokeCost = GourdShotRules::GetSmokeCost(shot);
    if (smokeCost > 0.0f && GourdRules::GetSmoke(gourd) < smokeCost)
        return GourdShotBlock::NoSmoke;
    const bool hasFreeSlot = std::any_of(shot.projectiles.begin(), shot.projectiles.end(), IsProjectileSlotFree);
    return hasFreeSlot ? GourdShotBlock::None : GourdShotBlock::NoProjectileSlot;
}

bool CanPay(GourdShot& shot, const Gourd& gourd, const Player& player) {
    const GourdShotBlock reason = BlockedReason(shot, gourd, player);
    if (reason != GourdShotBlock::None && reason != shot.blockedReason && IsTracing(shot)) {
        GameLog::InfoBounded<256>("GourdShot", "Blocked tick=%llu reason=%d stamina=%.3f smoke=%.6f",
                                  static_cast<unsigned long long>(shot.processedTick), static_cast<int>(reason),
                                  static_cast<double>(PlayerRules::GetStamina(player)),
                                  static_cast<double>(GourdRules::GetSmoke(gourd)));
    }
    shot.blockedReason = reason;
    return reason == GourdShotBlock::None;
}

// 空いている弾の枠に、1 発を出す。
void SpawnProjectile(GourdShot& shot, HIKARI::GameProjectObjectHandle player, Vec3 origin, Vec3 direction,
                     float groundClearance, bool fire, bool lead, bool awakened, const AimTarget& target) {
    const auto slot = std::find_if(shot.projectiles.begin(), shot.projectiles.end(), IsProjectileSlotFree);
    if (slot == shot.projectiles.end())
        return;
    GourdProjectile& projectile = *slot;
    // 冷却中の炎の域が残っていても発射間隔は延ばさない。古い域は表現側が次の更新で止める。
    const auto staleShell = projectile.shell.IsValid() ? projectile.shell : projectile.staleShell;
    projectile = {};
    projectile.staleShell = staleShell;
    projectile.active = true;
    projectile.id = shot.nextProjectileId++;
    projectile.spawnedTick = shot.processedTick;
    projectile.position = origin;
    // 水平回転の角度が 0 のときの計算順を保つ。
    projectile.direction = {direction.x * 1.0f + direction.z * 0.0f, direction.y,
                            direction.z * 1.0f - direction.x * 0.0f};
    projectile.ignoredPlayer = player;
    projectile.speed = awakened ? std::max(shot.awakenSpeed, 1.0f) : shot.initialSpeed;
    projectile.radius = awakened ? shot.awakenRadius : shot.projectileRadius;
    projectile.groundClearance = groundClearance;
    projectile.fire = fire;
    projectile.lead = lead;
    projectile.awakened = awakened;
    // 的を追う設定（awakenHomingDegrees が 0 より上）の時だけ、追う相手を覚える。既定は追わない：撃った時に狙った所へ
    // まっすぐ飛び、動く相手には外れることがある。
    if (awakened && shot.awakenHomingDegrees > 0.0f) {
        projectile.homing = target.object;
        projectile.homingOffset = target.offset;
        // 追う相手がいる時は、少し上へ撃ち出す（山なりに出て、相手へ曲がって行く）。
        if (target.object.value != 0u && shot.awakenLoft > 0.0f)
            projectile.direction = Normalize(Add(projectile.direction, Vec3{0.0f, shot.awakenLoft, 0.0f}), projectile.direction);
    }
}

bool Fire(HIKARI::WorldView& world, GourdShot& shot, Gourd& gourd, HIKARI::ObjectView playerObject, Player& player) {
    if (!CanPay(shot, gourd, player))
        return false;
    const float staminaBefore = PlayerRules::GetStamina(player), smokeBefore = GourdRules::GetSmoke(gourd);
    // 両方を先に照合する。煙不足でスタミナだけを失わず、0 の費用は制限そのものを外す。
    if (shot.staminaCost > 0.0f && !PlayerRules::TryConsumeStamina(player, shot.staminaCost, true))
        return false;
    const float smokeCost = GourdShotRules::GetSmokeCost(shot);
    if (smokeCost > 0.0f && !GourdRules::TryConsumeSmoke(gourd, smokeCost))
        return false;
    // 目覚めた弾かは、発射の瞬間に決める。
    const bool awakened = GourdShotRules::IsAwakened(shot);
    AimTarget aimed{};
    const Vec3 direction = Aim(world, shot, gourd, player, &aimed);
    // 火弾かは発射の瞬間に決める（飛んでいる間にヒョウタンの火弾の状態が切れても、この弾は火弾のまま）。
    const bool fire = GourdRules::IsFireShot(gourd);
    // 押し続けている間だけ連射が速くなる。構えからの一発目と、離した後の一発目は最初の間隔から。
    // 単発（rapidFire 切）は、いつも 1 発目として数える。
    shot.chainShots =
        shot.rapidFire && shot.phase == GourdShotPhase::Recovery && shot.chainHeld ? shot.chainShots + 1 : 1;
    shot.chainHeld = true;
    // 発射の瞬間に体の向きを撃つ向きへそろえる。
    PlayerRules::FaceDirection(player, direction);
    const Vec3 origin = Add(gourd.position, Scale(direction, gourd.height * 0.5f));
    Vec3 ground{};
    const bool grounded =
        GourdShotGround::Find(world, origin, shot.impactGroundReach, playerObject.GetHandle().value, ground);
    SpawnProjectile(shot, playerObject.GetHandle(), origin, direction, grounded ? origin.y - ground.y : -1.0f, fire,
                    shot.chainShots <= 1, awakened, aimed);
    GourdShotVisuals::QueueBurst(shot, GourdBurstKind::Muzzle, fire, origin, direction, 1.0f, awakened);
    GourdShotFogReturn::MarkFire(shot, origin, shot.muzzleFireFrames);
    PlayerRules::LockActions(player, shot.recoveryFrames);
    // 目覚めた砲撃は、反動で大きく押し戻される（水平にだけ。上へ撃っても地面へ押し込まない）。
    if (awakened)
        PlayerRules::AddRecoil(player, PlayerRules::FlatNormalize(Scale(direction, -1.0f)), shot.awakenRecoilDistance,
                               shot.awakenRecoilFrames, shot.recoilEasePower);
    else
        PlayerRules::AddRecoil(player, Scale(direction, -1.0f), shot.recoilDistance, shot.recoilFrames,
                               shot.recoilEasePower);
    // 火弾はヒョウタンの跳ねだけを大きくする（プレイヤーの反動＝立ち位置は変えない）。
    GourdRules::AddRecoil(gourd, Scale(direction, -1.0f),
                          shot.gourdRecoilDistance * (fire ? shot.fireGourdRecoilScale : 1.0f), shot.gourdRecoilFrames);
    shot.phase = GourdShotPhase::Recovery;
    shot.lastShotTick = shot.processedTick;
    shot.lastShotFire = fire;
    shot.lastShotAwakened = awakened;
    shot.nextFireTick =
        shot.processedTick + static_cast<uint64_t>(GourdShotRules::GetRepeatFrames(shot, shot.chainShots));
    shot.recoveryEndTick = shot.processedTick + static_cast<uint64_t>(shot.recoveryFrames);
    ++shot.shotsFired;
    shot.attackBuffer = 0;
    shot.muzzlePending = true;
    shot.muzzlePosition = origin;
    shot.muzzleDirection = direction;
    if (IsTracing(shot)) {
        // pellets は一度に出す弾の数。1 発に 1 つで、ログの形を保つために出す。
        GameLog::InfoBounded<512>(
            "GourdShot",
            "Shot tick=%llu ordinal=%llu chain=%d pellets=%d staminaBefore=%.3f stamina=%.3f smokeBefore=%.6f "
            "smoke=%.6f nextFireTick=%llu recoveryEnd=%llu position=(%.6f,%.6f,%.6f) direction=(%.6f,%.6f,%.6f) "
            "fire=%d fireSeconds=%.3f",
            static_cast<unsigned long long>(shot.processedTick), static_cast<unsigned long long>(shot.shotsFired),
            shot.chainShots, 1, static_cast<double>(staminaBefore),
            static_cast<double>(PlayerRules::GetStamina(player)), static_cast<double>(smokeBefore),
            static_cast<double>(GourdRules::GetSmoke(gourd)), static_cast<unsigned long long>(shot.nextFireTick),
            static_cast<unsigned long long>(shot.recoveryEndTick), static_cast<double>(origin.x),
            static_cast<double>(origin.y), static_cast<double>(origin.z), static_cast<double>(direction.x),
            static_cast<double>(direction.y), static_cast<double>(direction.z), static_cast<int>(fire),
            static_cast<double>(GourdRules::GetFireShotSeconds(gourd)));
    }
    return true;
}

// 構え・後隙の間に、プレイヤーへ歩きとローリングの扱いを毎 tick 伝える（PlayerSystem が使ったら消す）。
void RequestPlayerAllowances(const GourdShot& shot, Player& player) {
    if (shot.phase == GourdShotPhase::Windup) {
        PlayerRules::AllowWalkDuringAction(player, shot.shotMoveScale);
        PlayerRules::HoldRollInput(player);
        return;
    }
    if (shot.phase != GourdShotPhase::Recovery)
        return;
    const uint64_t since = shot.processedTick - shot.lastShotTick;
    if (since >= static_cast<uint64_t>(std::max(0, shot.moveCancelFrames)))
        PlayerRules::AllowWalkDuringAction(player, shot.shotMoveScale);
    // ローリングを始めるかは次の tick の PlayerSystem（実行順が前）が決めるので、1 F 先の経過で判断する。
    if (since + 1 >= static_cast<uint64_t>(std::max(0, shot.rollCancelFrames)))
        PlayerRules::AllowRollCancel(player);
    else
        PlayerRules::HoldRollInput(player);
}

// 後隙が明けていれば終える。ただし押し続けている（先行入力を含む）間は、次の発射まで連射を続ける
// （連射の間隔は 24 F からで後隙より長いことがあり、ここで止めると連射の表がずれる）。連射を待っているなら true。
bool EndRecovery(GourdShot& shot, Player& player) {
    const bool chaining = GourdShotRules::IsChaining(shot);
    if (shot.phase == GourdShotPhase::Recovery && shot.processedTick >= shot.recoveryEndTick && !chaining) {
        shot.phase = GourdShotPhase::Idle;
        // 連射を待つ間に延ばしたロックを、離した所で解く。
        PlayerRules::ReleaseActionLock(player);
        LogPhase(shot, "End");
    }
    return chaining;
}

// 押したのに撃てない時（煙・スタミナ不足）は、無反応にせず空撃ちの手応えを返す。
void StepDryFire(HIKARI::WorldView& world, GourdShot& shot, Gourd& gourd, Player& player) {
    if (shot.phase != GourdShotPhase::Idle || !shot.attackPressed || !PlayerRules::CanStartAction(player) ||
        GourdRules::IsAbsorbCommitted(gourd) || BlockedReason(shot, gourd, player) == GourdShotBlock::None)
        return;
    ++shot.dryFires;
    GourdRules::AddRecoil(gourd, Scale(Aim(world, shot, gourd, player), -1.0f), shot.feedback.dryFireKickDistance,
                          shot.feedback.dryFireKickFrames);
}

// 押し続け・先行入力があって撃てるなら、構えに入る。
void BeginWindup(HIKARI::WorldView& world, GourdShot& shot, Gourd& gourd, Player& player) {
    if (shot.phase != GourdShotPhase::Idle || !(shot.attackHeld || shot.attackBuffer > 0) ||
        !PlayerRules::CanStartAction(player) || GourdRules::IsAbsorbCommitted(gourd) || !CanPay(shot, gourd, player))
        return;
    // 吸い込みの後隙からは撃てる。後で走る GourdSystem が後隙を続けないように、ここで打ち切る。
    GourdRules::CancelAbsorbRecovery(gourd);
    // 目覚めた砲撃は、溜めが長い。
    const int windupFrames = GourdShotRules::GetWindupFrames(shot);
    shot.phase = GourdShotPhase::Windup;
    shot.beginTick = shot.processedTick;
    shot.nextFireTick = shot.beginTick + static_cast<uint64_t>(windupFrames);
    shot.attackBuffer = 0;
    if (GourdShotRules::IsAwakened(shot))
        GameSound::Play(Se::GourdChargeUp);
    // 発射 tick の PlayerSystem（実行順が前）が先に走るため、その境界までロックをつなぐ。
    // 発射時刻は増やさず、同じ tick の Fire が後隙のロックに置き換える。
    PlayerRules::LockActions(player, windupFrames + 1);
    // 押した瞬間から構えが見えるように、発射までヒョウタンを後ろへ引く。発射の反動がそこから続く。
    GourdRules::AddRecoil(gourd, Scale(Aim(world, shot, gourd, player), -1.0f), shot.gourdWindupPull, windupFrames);
    LogPhase(shot, "Begin");
}

// 構えが明けた tick と、連射の次の発射の tick に撃つ。
void FireWhenDue(HIKARI::WorldView& world, GourdShot& shot, Gourd& gourd, HIKARI::ObjectView playerObject,
                 Player& player) {
    if (shot.phase == GourdShotPhase::Windup && shot.processedTick >= shot.nextFireTick) {
        if (!Fire(world, shot, gourd, playerObject, player))
            shot.phase = GourdShotPhase::Idle;
    } else if (shot.rapidFire && shot.phase == GourdShotPhase::Recovery && shot.processedTick >= shot.nextFireTick &&
               (shot.attackHeld || shot.attackBuffer > 0)) {
        Fire(world, shot, gourd, playerObject, player);
    }
}

// 構えの間と押し続けている間は撃つ向きへ振り向く。離した後の後隙は、歩き出せるまで向きを変えない
// （歩き出せたら、歩く向き・ロック対象へ普段どおり振り向く）。
void TurnToAim(HIKARI::WorldView& world, GourdShot& shot, const Gourd& gourd, Player& player) {
    const bool walkable =
        shot.processedTick - shot.lastShotTick >= static_cast<uint64_t>(std::max(0, shot.moveCancelFrames));
    if (shot.phase == GourdShotPhase::Windup || (shot.phase == GourdShotPhase::Recovery && shot.attackHeld)) {
        // 狙いを残す：ボスが「撃とうとしている」かを読む（GourdShotRules::GetAimDirection）。
        shot.aimOrigin = gourd.position;
        shot.aimDirection = Aim(world, shot, gourd, player);
        PlayerRules::SetAimTurn(player, shot.aimDirection, shot.aimTurnSpeed);
    } else if (shot.phase == GourdShotPhase::Recovery && !walkable)
        PlayerRules::SetAimTurn(player, PlayerRules::GetFacing(player), 0.0f);
}

void StepPhase(HIKARI::WorldView& world, GourdShot& shot, Gourd& gourd, HIKARI::ObjectView playerObject,
               Player& player) {
    const bool wantsAttack = shot.attackHeld || shot.attackBuffer > 0;
    // ローリングの移動が終わった後なら、攻撃（押し続け・先行入力）でローリングの残りを打ち切って構えへ移る。
    if (shot.phase == GourdShotPhase::Idle && shot.enabled && gourd.enabled && wantsAttack &&
        BlockedReason(shot, gourd, player) == GourdShotBlock::None)
        PlayerRules::TryEndRollForAction(player);
    // 自分の動作ロック中は CanStartAction が false になるので、継続は通常状態と生存を確認する。
    // 演出の間（ボスの登場）は撃てない。
    if (!shot.enabled || !gourd.enabled || !PlayerRules::IsAlive(player) ||
        PlayerRules::GetState(player) != PlayerState::Normal || PlayerRules::IsCinematicHeld(player)) {
        if (shot.phase != GourdShotPhase::Idle)
            LogPhase(shot, "Interrupted");
        shot.phase = GourdShotPhase::Idle;
        return;
    }
    const bool chaining = EndRecovery(shot, player);
    if (!shot.attackHeld)
        shot.chainHeld = false;
    // 後隙の途中でも、攻撃を離して吸い込みを押していれば（先行入力を含む）、反動の後から吸い込みの構えへ移れる。
    // 同じ tick の GourdSystem（実行順が後）が、解いたロックを見て吸い込みを始める。
    if (shot.phase == GourdShotPhase::Recovery && !shot.attackHeld && gourd.enabled && GourdRules::WantsAbsorb(gourd) &&
        shot.processedTick >= shot.lastShotTick + static_cast<uint64_t>(std::max(0, shot.absorbCancelFrames))) {
        shot.phase = GourdShotPhase::Idle;
        shot.attackBuffer = 0;
        PlayerRules::ReleaseActionLock(player);
        LogPhase(shot, "AbsorbCancel");
        return;
    }
    // 連射を待つ間は、次の発射 tick の PlayerSystem（実行順が前）が回復などを始めないように、
    // その境界までロックを延ばす。
    if (chaining)
        PlayerRules::LockActions(player, static_cast<int>(shot.nextFireTick - shot.processedTick) + 1);
    StepDryFire(world, shot, gourd, player);
    BeginWindup(world, shot, gourd, player);
    FireWhenDue(world, shot, gourd, playerObject, player);
    TurnToAim(world, shot, gourd, player);
    RequestPlayerAllowances(shot, player);
}

// 爆ぜた点の足元で霧を押し広げる予約を積む。霧を押す力は重なる流体の域すべてに効く。爆ぜた点で押すと炎の域の中身まで
// 壁へ吹き飛ぶので、真下の地面を探して足元の霧だけを押す（高い所ほど弱く、届かなければ押さない）。
void AddGroundPush(HIKARI::WorldView& world, GourdShot& shot, Vec3 position, uint64_t ignoredObject) {
    auto& push = shot.groundPushes[shot.groundPushCursor % kGourdGroundPushCapacity];
    ++shot.groundPushCursor;
    Vec3 ground{};
    const bool grounded = GourdShotGround::Find(world, position, shot.impactGroundReach, ignoredObject, ground);
    push.pending = grounded;
    push.scale = grounded ? VectorMath::Clamp01(1.0f - (position.y - ground.y) / shot.impactGroundReach) : 0.0f;
    if (grounded)
        position = {ground.x, ground.y + shot.impactGroundOffset, ground.z};
    push.position = position;
}

bool ApplyHit(HIKARI::WorldView& world, const GourdShot& shot, const GourdProjectile& projectile, uint64_t target,
              float& health) {
    // 当たった物体の値（物理の問い合わせの objectHandle）に、世界の印を付けて手綱にする。
    HIKARI::GameProjectObjectHandle handle{};
    handle.world = world.GetHandle();
    handle.value = target;
    Damageable* damageable = HIKARI::Extend::EntityOf(handle).Get<Damageable>();
    if (damageable == nullptr)
        return false;
    const auto& d = projectile.direction;
    const bool accepted =
        damageable->Apply(GourdShotRules::GetProjectileDamage(shot, projectile), HIKARI::Vec3{d.x, d.y, d.z});
    if (accepted && projectile.fire)
        ++damageable->fireHitCount;
    // 押して最初の 1 発と火弾は、この命中の手応えだけを強めてもらう（両方なら強い方）。
    float push = 1.0f;
    int stop = 0;
    if (projectile.lead) {
        push = shot.leadHitCameraScale;
        stop = shot.leadHitStopFrames;
    }
    if (projectile.fire) {
        push = std::max(push, shot.fireHitCameraScale);
        stop = std::max(stop, shot.fireHitStopFrames);
    }
    if (projectile.awakened) {
        push = std::max(push, shot.awakenHitCameraScale);
        stop = std::max(stop, shot.awakenHitStopFrames);
    }
    if (accepted && (projectile.lead || projectile.fire || projectile.awakened))
        damageable->Boost(push, stop);
    health = damageable->Health();
    return accepted;
}

void LogProjectile(const GourdShot& shot, const GourdProjectile& projectile, const char* event, uint64_t hitObject = 0,
                   bool damageAccepted = false, float health = 0.0f) {
    if (!IsTracing(shot))
        return;
    GameLog::InfoBounded<512>(
        "GourdShot",
        "%s tick=%llu id=%llu distance=%.6f speed=%.6f radius=%.6f density=%.6f damage=%.6f fire=%d "
        "hitObject=%llu damageAccepted=%d health=%.6f position=(%.6f,%.6f,%.6f)",
        event, static_cast<unsigned long long>(shot.processedTick), static_cast<unsigned long long>(projectile.id),
        static_cast<double>(projectile.distance), static_cast<double>(projectile.speed),
        static_cast<double>(projectile.radius), static_cast<double>(projectile.densityScale),
        static_cast<double>(GourdShotRules::GetProjectileDamage(shot, projectile)), static_cast<int>(projectile.fire),
        static_cast<unsigned long long>(hitObject), static_cast<int>(damageAccepted), static_cast<double>(health),
        static_cast<double>(projectile.position.x), static_cast<double>(projectile.position.y),
        static_cast<double>(projectile.position.z));
}

// 目覚めた弾が大蛇に当たった時、飛んだ長さがこれより短ければ、弾の炎をその場で消す (m)。
constexpr float kCometClearMeters = 14.0f;

// 目覚めた弾：狙った相手の今の所へ、awakenHomingDegrees (度/秒) まで向きを変える。相手が後ろへ回ったら追わない
// （通り過ぎた弾が引き返して回り続けない）。
void Home(HIKARI::WorldView& world, const GourdShot& shot, GourdProjectile& projectile, float dt) {
    if (shot.awakenHomingDegrees <= 0.0f || projectile.homing.value == 0u)
        return;
    const HIKARI::ObjectView target = world.FindObject(projectile.homing);
    HIKARI::GameProjectTransform transform{};
    if (!target.IsValid() || !target.GetWorldTransform(transform))
        return;
    const Vec3 to = Difference(Add(transform.position, projectile.homingOffset), projectile.position);
    const float distance = VectorMath::Length(to);
    if (distance < 0.5f)
        return;
    const Vec3 want = Scale(to, 1.0f / distance);
    const float cosine = std::clamp(VectorMath::Dot(projectile.direction, want), -1.0f, 1.0f);
    if (cosine <= 0.0f)
        return;
    const float angle = std::acos(cosine);
    if (angle <= 1.0e-4f)
        return;
    const float limit = shot.awakenHomingDegrees * VectorMath::kRadiansPerDegree * dt;
    projectile.direction =
        Normalize(VectorMath::TurnToward(projectile.direction, want, std::min(1.0f, limit / angle)), want);
}

void StepProjectile(HIKARI::WorldView& world, HIKARI::ObjectView owner, GourdShot& shot, GourdProjectile& projectile,
                    float dt) {
    if (projectile.spawnedTick == shot.processedTick) {
        // 同じ描画フレームで砲口に源を作り、次の移動から最初の区間もスイープで調べる。
        LogProjectile(shot, projectile, "ProjectileSpawn");
        return;
    }
    // 目覚めた弾は、遠くまで同じ速さ・同じ大きさで飛び、的を追う。
    const bool special = projectile.awakened;
    const float range = special ? std::max(shot.awakenRange, 1.0f) : shot.range;
    if (special)
        Home(world, shot, projectile, dt);
    const float speed =
        special ? std::max(shot.awakenSpeed, 1.0f) : GourdShotRules::GetSpeedAtDistance(shot, projectile.distance);
    const float step = std::min(speed * dt, std::max(0.0f, range - projectile.distance));
    HIKARI::GameProjectPhysicsShapeCastQuery query{};
    query.shape.type = HIKARI::GameProjectPhysicsShapeType::Sphere;
    query.shape.radius =
        special ? std::max(shot.awakenRadius, 0.01f) : GourdShotRules::GetRadiusAtDistance(shot, projectile.distance);
    query.startPosition = projectile.position;
    query.direction = projectile.direction;
    query.maxDistance = step;
    query.filter.ignoredObjectHandle = projectile.ignoredPlayer.value;
    query.filter.includeTriggers = 0;
    HIKARI::GameProjectPhysicsHit hit{};
    const bool physicsHit = step > 0.0f && world.GetPhysicsQueries().ShapeCast(query, hit) &&
                            hit.objectHandle != owner.GetHandle().value &&
                            hit.objectHandle != projectile.ignoredPlayer.value;
    // 物理の当たりを持たない的（大蛇）も、物理で当たった所までの通り道で調べる（地面や岩の向こうには当てない）。
    const float reach = physicsHit ? std::clamp(hit.distance, 0.0f, step) : step;
    ShotTargets::Hit target{};
    const bool targetHit = step > 0.0f && ShotTargets::Sweep(projectile.position, projectile.direction, reach,
                                                             query.shape.radius, shot.processedTick, target);
    const bool didHit = physicsHit || targetHit;
    const uint64_t hitObject = targetHit ? target.owner : hit.objectHandle;
    const float traveled = targetHit ? target.distance : reach;
    projectile.distance = std::min(range, projectile.distance + traveled);
    projectile.position = Add(projectile.position, Scale(projectile.direction, traveled));
    projectile.speed = special ? speed : GourdShotRules::GetSpeedAtDistance(shot, projectile.distance);
    projectile.radius = special ? query.shape.radius : GourdShotRules::GetRadiusAtDistance(shot, projectile.distance);
    projectile.densityScale = special ? 1.0f : GourdShotRules::GetDensityAtDistance(shot, projectile.distance);
    if (didHit) {
        float health = 0.0f;
        bool accepted = false;
        if (targetHit) {
            // 威力は弾の規則のまま渡し、部位ごとの割合は的の持ち主が決める。
            ShotTargets::Report(target, GourdShotRules::GetProjectileDamage(shot, projectile), projectile.direction,
                                projectile.lead || projectile.fire || projectile.awakened, projectile.position,
                                projectile.fire);
            accepted = true;
        } else {
            accepted = ApplyHit(world, shot, projectile, hitObject, health);
        }
        LogProjectile(shot, projectile, targetHit ? "ProjectileHitTarget" : "ProjectileHit", hitObject, accepted,
                      health);
        projectile.active = false;
        projectile.waitingForVisualUpdate = true;
        // 遠くで当たるほど威力が落ちる規則に合わせ、命中の派手さも射程端へ向けて抑える（目覚めた弾は落ちない）。
        const float farBlend = special ? 0.0f : GourdShotRules::GetFalloffFraction(shot, projectile.distance);
        // 体に重なる所で爆ぜると隠れて小さく暗く見えるので、飛んで来た距離を超えない範囲で手前へ戻す。
        const float standoff =
            std::min(special ? shot.awakenImpactStandoff : shot.impactStandoff, projectile.distance);
        const Vec3 burst = Add(projectile.position, Scale(projectile.direction, -standoff));
        // 目覚めた弾が大蛇に当たった時に、流体の爆発も出すかは項目で決める（出さなくても、大蛇の煙の域の中で炎を噴く）。
        GourdShotVisuals::QueueBurst(shot, GourdBurstKind::Impact, projectile.fire, burst, projectile.direction,
                                     1.0f - (1.0f - shot.impactFarScale) * farBlend, special,
                                     !(special && targetHit) || shot.awakenImpactOnTarget,
                                     targetHit && target.part == ShotTargets::Part::Head);
        GourdShotFogReturn::MarkFire(shot, burst, shot.impactFireFrames);
        if (projectile.fire)
            GameSound::PlayAt(Se::GourdFireHit, {burst.x, burst.y, burst.z});
        projectile.flashFramesLeft = shot.shellFlashFrames;
        // 目覚めた弾の火の玉は、尾の粒子が消えるまで資産を残す（発するのは止める）。
        projectile.fadeFramesLeft = special ? std::max(shot.awakenCometFadeFrames, shot.shellFlashFrames)
                                            : std::max(shot.shellFadeFrames, shot.shellFlashFrames);
        // 大蛇に当てた時は、弾の域で閃きを弾かない（命中は全画面の効果・止め・カメラ・振動で見せる）。すぐそばで当てた時は、
        // 弾の炎もその場で消す（撃ったばかりの炎が、当たった所に塊で残る）。
        if (special && targetHit) {
            projectile.flashFramesLeft = 0;
            if (projectile.distance < kCometClearMeters)
                projectile.fadeFramesLeft = 0;
        }
        AddGroundPush(world, shot, projectile.position, hitObject);
        GourdShotFogReturn::Queue(world, shot, projectile, hitObject);
    } else if (projectile.distance >= range) {
        LogProjectile(shot, projectile, "Dissipate");
        projectile.active = false;
        projectile.waitingForVisualUpdate = true;
        projectile.fadeFramesLeft = special ? shot.awakenCometFadeFrames : shot.shellFadeFrames;
        AddGroundPush(world, shot, projectile.position, 0);
        GourdShotFogReturn::Queue(world, shot, projectile, 0);
    } else if (TraceInterval::Due(shot.traceEveryFrames, shot.processedTick)) {
        LogProjectile(shot, projectile, "ProjectileStep");
    }
}

} // namespace

void GourdShotSystem::Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    HIKARI::GameProjectInputActionState action{};
    const bool valid = world.GetInput().GetAction("Gameplay.Attack", action);
    ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView, GourdShot& shot) {
        shot.attackHeld = valid && action.down;
        if (valid && action.pressed) {
            shot.attackBuffer = shot.inputBufferFrames;
            shot.attackPressed = true;
        }
    });
}

void GourdShotSystem::PreFixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView object, GourdShot& shot) {
        shot.processedTick = frame.fixedTickIndex;
        const bool found = WithShooter(object, [&](Gourd& gourd, HIKARI::ObjectView playerObject, Player& player) {
            StepPhase(world, shot, gourd, playerObject, player);
        });
        if (!found)
            shot.phase = GourdShotPhase::Idle;
        shot.attackPressed = false;
        shot.attackBuffer = std::max(0, shot.attackBuffer - 1);
    });
}

void GourdShotSystem::FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame) || frame.fixedDt <= 0.0f)
        return;
    ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView object, GourdShot& shot) {
        GourdShotFogReturn::Step(shot);
        for (auto& projectile : shot.projectiles) {
            projectile.flashFramesLeft = std::max(0, projectile.flashFramesLeft - 1);
            projectile.fadeFramesLeft = std::max(0, projectile.fadeFramesLeft - 1);
            if (projectile.active)
                StepProjectile(world, object, shot, projectile, frame.fixedDt);
        }
    });
}

void GourdShotSystem::LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView object, GourdShot& shot) {
        if (GourdShotRules::IsFiring(shot)) {
            WithShooter(object, [&](Gourd& gourd, HIKARI::ObjectView, Player& player) {
                GourdRules::SetAimOverride(gourd, Aim(world, shot, gourd, player));
            });
        }
        GourdShotVisuals::Update(world, object, shot);
    });
}

void GourdShotSystem::PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    uint32_t submitted = 0;
    ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView object, GourdShot& shot) {
        GourdShotVisuals::Render(world, object, shot, submitted);
        GourdShotFogReturn::Render(world, object, shot, submitted, SmokePerVolume(object));
    });
}

void GourdShotSystem::OnWorldDetached(HIKARI::WorldView& world) {
    ShotTargets::Clear();
    ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView, GourdShot& shot) {
        GourdShotVisuals::Stop(world, shot);
        GourdShotFogReturn::Clear(shot);
    });
}

} // namespace Project_TD2_2
