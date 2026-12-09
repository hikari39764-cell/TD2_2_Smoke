#include "BossSystem.h"

#include <algorithm>

#include "HIKARI/Project/ActionViews.h"
#include "BossDetonation.h"
#include "BossFeedback.h"
#include "BossFireOrb.h"
#include "BossGourdLink.h"
#include "BossHealth.h"
#include "BossHealthBars.h"
#include "BossIntro.h"
#include "BossIntroComponent.h"
#include "BossLockTarget.h"
#include "BossMath.h"
#include "BossMoveExecutor.h"
#include "BossObserver.h"
#include "BossPhaseShift.h"
#include "BossPhaseShiftComponent.h"
#include "BossPierce.h"
#include "BossPose.h"
#include "BossReachProbe.h"
#include "BossSmoke.h"
#include "BossStateMachine.h"
#include "BossTableLoader.h"
#include "BossTransform.h"
#include "BossVisuals.h"
#include "BossWaves.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameSession.h"
#include "../Common/GameLog.h"
#include "../Common/SessionMemory.h"
#include "../Common/TraceInterval.h"
#include "../BossBody/BossBodyComponent.h"
#include "../BossBody/BossBodyVisuals.h"
#include "../BossBody/BossCinematicFx.h"
#include "../BossBody/BossIntroActor.h"
#include "../BossBody/BossIntroCamera.h"
#include "../BossBody/BossIntroEffects.h"
#include "../BossBody/BossPhaseShiftCamera.h"
#include "../BossBody/BossPhaseTwoField.h"
#include "../Combat/Damageable.h"
#include "../Final/FinalCoilShow.h"
#include "../Final/FinalEndingComponent.h"
#include "../Final/FinalEndingRules.h"
#include "../Final/FinalEndingShow.h"
#include "../Final/FinalGloom.h"
#include "../Final/FinalPhaseComponent.h"
#include "../Final/FinalPhaseRules.h"
#include "../Final/FinalPhaseShow.h"
#include "../Final/SerpentComponent.h"
#include "../Final/FinalShowCamera.h"
#include "../Player/PlayerRules.h"

namespace Project_TD2_2 {
namespace {

// 登場の演出の間、プレイヤーの入力を止めておく長さ（毎 tick 入れ直す。tick の順がずれても途切れない）。
constexpr int kCinematicHoldTicks = 2;
// 貫通の型が駆ける間、プレイヤーの体がボスの体とぶつからない長さ（同じく毎 tick 入れ直す）。
constexpr int kPassThroughTicks = 2;
// 体がこの高さ（m）より上にある間は、通った跡の煙を地面に残さない。
constexpr float kTrailMaxHeight = 0.5f;
// 変わり目の演出がプレイヤーを置き直す時の、置き場所の頼みの出し元と優先度。
constexpr uint64_t kShiftPlaceSource = 0x5444325348494654ull;
constexpr int32_t kShiftPlacePriority = 50;
// 置いた次の tick に、足がこれより深く地面の下にあれば中心を持ち上げる (m)。
constexpr float kStandTolerance = 0.02f;

using GameSession::IsPlaying;
using namespace BossMath;

// 同じ物体の見た目の部品：登場・変わり目の演出・体の見た目・第 3 段階の入りの演出（無ければ nullptr：その見た目を
// 出さない）。
struct BossLookParts {
    BossIntro* intro = nullptr;
    BossPhaseShift* shift = nullptr;
    BossBody* body = nullptr;
    FinalPhase* final = nullptr;
    FinalEnding* ending = nullptr;
};

// 同じ物体の見た目の部品を集めて callback(const BossLookParts&) に渡す（参照はコールバックの中だけで使う）。
template <class Callback>
void WithLookParts(HIKARI::ObjectView object, Callback&& callback) {
    callback(BossLookParts{
        ComponentLookup::GameOnObject<BossIntro>(object), ComponentLookup::GameOnObject<BossPhaseShift>(object),
        ComponentLookup::GameOnObject<BossBody>(object), ComponentLookup::GameOnObject<FinalPhase>(object),
        ComponentLookup::GameOnObject<FinalEnding>(object)});
}

bool HasBoss() {
    bool found = false;
    ComponentLookup::ForEachGame<Boss>([&](HIKARI::ObjectView, Boss&) { found = true; });
    return found;
}

void Initialize(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, BossIntro* intro) {
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    boss.ground = {transform.position.x, transform.position.y - boss.bodyHalfHeight, transform.position.z};
    const Vec3 forward = Rotate(transform.rotation, {0.0f, 0.0f, 1.0f});
    boss.yaw = YawOf(forward);
    boss.random = static_cast<uint32_t>(boss.randomSeed) * kBossRandomSeedMix + 1u;
    boss.floatHeight = boss.floatTarget = std::clamp(0.5f, boss.floatMin, std::max(boss.floatMin, boss.floatMax));
    boss.fx.lastBodyPosition = boss.ground;
    boss.state = BossState::Idle;
    boss.initialized = true;
    // 登場（同じ物体の登場の部品。無ければ登場をしない）は Play の間に 1 度だけ：やり直し（シーンの読み直し）の後は、
    // Play の覚え書き（シーンをまたぐ SessionMemory）が覚えている。
    if (intro != nullptr) {
        const SessionMemory* memory = CurrentSessionMemory();
        BossIntroRules::Begin(boss, *intro, memory != nullptr && memory->bossIntroSeen);
        // 役者（骨格の動画で演じる体）を探す。いなければ登場をしない。登場をしない時は、役者と落ちている部品を隠す。
        if (!BossIntroActor::Find(world, *intro))
            BossIntroRules::Cancel(*intro);
        if (!BossIntroRules::Holding(intro))
            BossIntroActor::Hide(world, *intro);
    }
    BossTableLoader::Load(world, boss);
}

void Trace(const Boss& boss, const Damageable* health) {
    if (!TraceInterval::Due(boss.traceEveryFrames, boss.tick))
        return;
    // 規則の剣の構え（握り・向き）。姿勢の切り替えでどれだけ跳ぶかを tick ごとに見るための確かめ用。
    const BossSwordPose& sword = boss.swordPose;
    GameLog::InfoBounded<640>(
        "Boss",
        "Trace tick=%llu state=%d phase=%d move=%d stateFrame=%d ground=(%.3f,%.3f,%.3f) yaw=%.3f "
        "height=%.3f float=%.3f stun=%.3f stunCount=%d health=%.3f fluid=%d "
        "grip=(%.3f,%.3f,%.3f) sword=(%.4f,%.4f,%.4f) "
        "bossPhase=%d shiftLeft=%d maxHealth=%.3f invulnerable=%d",
        static_cast<unsigned long long>(boss.tick), static_cast<int>(boss.state), static_cast<int>(boss.phase),
        boss.move, boss.stateFrame, static_cast<double>(boss.ground.x), static_cast<double>(boss.ground.y),
        static_cast<double>(boss.ground.z), static_cast<double>(boss.yaw), static_cast<double>(boss.height),
        static_cast<double>(boss.floatHeight), static_cast<double>(boss.stun), boss.stunCount,
        health ? static_cast<double>(health->Health()) : -1.0, static_cast<int>(boss.fluidAccepted),
        static_cast<double>(sword.grip.x), static_cast<double>(sword.grip.y), static_cast<double>(sword.grip.z),
        static_cast<double>(sword.direction.x), static_cast<double>(sword.direction.y),
        static_cast<double>(sword.direction.z), boss.lastPhaseNumber, boss.phaseShiftLeft,
        health ? static_cast<double>(health->maxHealth) : -1.0, health ? static_cast<int>(health->invulnerable) : -1);
}

bool RequestShiftTeleport(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle player, Vec3 position,
                          Quat rotation, uint8_t clearVelocity) {
    HIKARI::GameProjectKinematicTeleport teleport{};
    teleport.objectHandle = player.value;
    teleport.sourceId = kShiftPlaceSource;
    teleport.priority = kShiftPlacePriority;
    teleport.position = position;
    teleport.rotation = rotation;
    teleport.clearVelocity = clearVelocity;
    return world.GetMotion().RequestTeleport(teleport);
}

// 高低のある地面へ置き直した直後、足が埋まっていれば当たりの中心を持ち上げる。
void KeepPlayerAboveGround(HIKARI::WorldView& world, const Boss& boss, HIKARI::GameProjectObjectHandle playerObject) {
    const HIKARI::ObjectView object = world.FindObject(playerObject);
    HIKARI::GameProjectTransform transform{};
    if (!object.IsValid() || !object.GetWorldTransform(transform))
        return;
    const BossPhaseShiftRules::PlayerStand stand =
        BossPhaseShiftRules::MeasurePlayerStand(world, playerObject, transform.position, boss.ground.y);
    const float feet = transform.position.y - stand.halfHeight;
    if (!stand.groundFound || feet >= stand.ground - kStandTolerance)
        return;
    const bool placed = RequestShiftTeleport(
        world, playerObject, {transform.position.x, stand.ground + stand.halfHeight, transform.position.z},
        transform.rotation, 0u);
    GameLog::InfoBounded<200>("Boss", "ShiftPlaceFix tick=%llu ok=%d feet=%.3f ground=%.3f lift=%.3f",
                              static_cast<unsigned long long>(boss.tick), static_cast<int>(placed),
                              static_cast<double>(feet), static_cast<double>(stand.ground),
                              static_cast<double>(stand.ground + stand.halfHeight - transform.position.y));
}

void PlacePlayerForShift(BossFrame& frame) {
    HIKARI::WorldView& world = frame.world;
    Boss& boss = frame.boss;
    const BossIntro* intro = frame.intro;
    Player* player = frame.player;
    // 演出の間（登場・フェーズの変わり目）は、プレイヤーの入力を止めて無敵にする（毎 tick 入れ直す。
    // PlayerSystem が tick ごとに減らす）。変わり目の閃光の後の tick に、プレイヤーを押し出す。
    if (player != nullptr && (BossIntroRules::Cinematic(intro) || BossPhaseShiftRules::Cinematic(frame.shift)))
        PlayerRules::HoldForCinematic(*player, kCinematicHoldTicks);
    if (BossPhaseShiftRules::TakePlaceCheck(frame.shift) && player != nullptr && frame.playerObject.value != 0u)
        KeepPlayerAboveGround(world, boss, frame.playerObject);
    // 変わり目の演出が舞台を決めた tick：プレイヤーをボスの正面へ置き直す（演出の間は入力が止まっている）。
    HIKARI::GameProjectFloat3 placeAt{}, placeFacing{};
    if (BossPhaseShiftRules::TakePlacement(frame.shift, placeAt, placeFacing) && player != nullptr &&
        frame.playerObject.value != 0u) {
        // 置く高さ：演出が決めた placeAt の y は「ボスの足元＋shiftPlayerLift」（足元の高さ）。
        // 物体の位置はコライダーの中心なので、
        // 地面に高さの半分を足して中心を置く（x・z・向きは変えない）。
        const float lift = placeAt.y - boss.ground.y;
        const BossPhaseShiftRules::PlayerStand stand =
            BossPhaseShiftRules::MeasurePlayerStand(world, frame.playerObject, placeAt, boss.ground.y);
        placeAt.y = stand.ground + stand.halfHeight + lift;
        BossPhaseShiftRules::NotePlaced(frame.shift);
        const bool placed =
            RequestShiftTeleport(world, frame.playerObject, placeAt, YawRotation(YawOf(placeFacing)), 1u);
        PlayerRules::FaceDirection(*player, placeFacing);
        GameLog::InfoBounded<240>(
            "Boss", "ShiftPlacePlayer tick=%llu ok=%d at=(%.2f,%.2f,%.2f) ground=%.3f half=%.3f src=%s/%s",
            static_cast<unsigned long long>(boss.tick), static_cast<int>(placed), static_cast<double>(placeAt.x),
            static_cast<double>(placeAt.y), static_cast<double>(placeAt.z), static_cast<double>(stand.ground),
            static_cast<double>(stand.halfHeight), stand.groundFound ? "ray" : "boss",
            stand.halfHeightRead ? "ray" : "fallback");
    }
}

void PublishFlags(const BossFrame& frame) {
    Boss& boss = frame.boss;
    const BossIntro* intro = frame.intro;
    // 第 3 段階（体は崖から落ちて大蛇になる）では、ボスの条を出さない。ただし島の上の戦いの間は、条に大蛇の HP を出す。
    boss.shownBar = BossIntroRules::BarShown(intro) && boss.lastPhaseNumber < 3 ? 1.0f : 0.0f;
    boss.barMaxHealth = 0.0f;
    if (boss.lastPhaseNumber >= 3) {
        // 演出のカットの間（入りの最後の吹き飛ばし・巻き付きの見せ方）は、条を画面に重ねない。
        const bool cut = FinalPhaseRules::Cinematic(frame.final);
        ComponentLookup::ForEachGame<Serpent>([&boss, cut](HIKARI::ObjectView, Serpent& serpent) {
            if (serpent.state.mode != SerpentMode::Arena || serpent.arena.maxHealth <= 0.0f)
                return;
            boss.barHealth = std::max(serpent.arena.health, 0.0f);
            boss.barMaxHealth = serpent.arena.maxHealth;
            boss.barSeconds = serpent.modeSeconds;
            boss.shownBar = cut ? 0.0f : 1.0f;
        });
    }
    // 名前の札：1 は登場の演出（第一形態の名前）、2 は変わり目の演出（第二形態の名前）。
    boss.shownName = BossIntroRules::NameShown(intro)              ? 1.0f
                     : BossPhaseShiftRules::NameShown(frame.shift) ? 2.0f
                                                                   : 0.0f;
    boss.shownCinematic = BossIntroRules::Cinematic(intro) || BossPhaseShiftRules::Cinematic(frame.shift) ||
                                  FinalPhaseRules::Cinematic(frame.final) || FinalEndingRules::Cinematic(frame.ending)
                              ? 1.0f
                              : 0.0f;
    if (BossIntroRules::Started(intro)) {
        if (SessionMemory* memory = CurrentSessionMemory())
            memory->bossIntroSeen = true;
    }
}

BossBrainContext BuildBrainContext(const BossFrame& frame, HIKARI::ObjectView object, const Damageable* health) {
    Boss& boss = frame.boss;
    BossBrainContext context{boss, object.GetHandle()};
    if (frame.player != nullptr)
        context.playerDistance = FlatLength(Sub(frame.playerCenter, boss.ground));
    context.phaseNumber = boss.lastPhaseNumber;
    // 発生条件の HP は、いまの条ではなく 2 本の条の合計を基準にする。
    if (health != nullptr && boss.healthBarsReady)
        context.healthPercent = BossHealthBars::TotalPercent(boss, *health);
    return context;
}

void LeaveBodyTrail(BossFrame& frame) {
    Boss& boss = frame.boss;
    // ボスが動いた跡にも煙が残る（bossResidueStep ごとに 1 回ぶん。吸い込める）。
    // 空中を動いた分は数えない。
    if (boss.height < kTrailMaxHeight)
        boss.fx.bodyTrail += FlatLength(Sub(boss.ground, boss.fx.lastBodyPosition));
    boss.fx.lastBodyPosition = boss.ground;
    if (boss.fx.bodyTrail >= boss.bossResidueStep) {
        boss.fx.bodyTrail = 0.0f;
        boss.fx.bodySmokeRate = boss.bossResidue / frame.dt;
    }
}

// ボス 1 体の 1 tick：プレイヤーを見る → 登場・HP の条・変わり目を進める → 状態を進める → 受けた当たりを読む →
// 通った跡の煙 → 斬撃 → 規則の剣の向き → 体の物体の置き場所。
void StepBoss(BossFrame& frame, HIKARI::ObjectView object, Damageable* health, const BossGearSight& gear,
              IBossBrain& brain) {
    HIKARI::WorldView& world = frame.world;
    Boss& boss = frame.boss;
    BossIntro* intro = frame.intro;
    Player* player = frame.player;
    const Vec3 playerCenter = frame.playerCenter;
    BossObserver::Observe(world, boss, player, playerCenter, gear, frame.dt);
    // プレイヤーの位置（見た目だけが読む：近い時は胴の煙を薄くする。規則は使わない）。
    boss.lookTarget = playerCenter;
    boss.lookTargetSeen = player != nullptr;
    if (intro != nullptr) {
        if (player != nullptr)
            BossIntroRules::Face(boss, *intro, playerCenter);
        BossIntroRules::Step(world, boss, *intro);
    }
    BossHealthBars::Step(boss);
    BossPhaseShiftRules::Step(world, boss, frame.shift);
    // 第 3 段階の入りの演出（2 本目の条が空になった次の tick から。プレイヤーを止めて置き直すのもここ）。
    FinalPhaseRules::Step(frame, object);
    // 第 3 段階の締めの演出（追跡戦で大蛇の頭に近づいた tick から。プレイヤーの雲と大蛇の頭を表で動かすのもここ）。
    FinalEndingRules::Step(frame, object);
    PlacePlayerForShift(frame);
    PublishFlags(frame);
    BossMoveExecutor::StepFloat(boss);
    BossBrainContext context = BuildBrainContext(frame, object, health);
    // この tick に読む命中は、前の tick の終わり（＝この tick の始め）の状態の間に当たったもの。後隙だったなら
    // その技が咎められた（体を動かすと後隙が終わって待機へ戻ることがあるので、先に覚える）。
    const int recoveryRow = boss.state == BossState::Act && boss.phase == BossActPhase::Post ? boss.move : -1;
    // 狙いのずれのねじりは、状態を進める（刀の当たりを見る）前に決める（この tick の当たりと見た目を同じ向きにする）。
    BossMoveExecutor::StepAimTwist(frame);
    BossStateMachine::Step(frame, brain, context);
    // 動きを進めてからダメージを読む。気絶を始めた tick に残り時間を減らさないため。
    if (health != nullptr)
        BossObserver::NotePunished(boss, recoveryRow, BossHealth::Sync(frame, object, *health));
    // 貫通の型が駆けている間は、プレイヤーが体に押し返されずに突き抜けられる（被弾で打ち切られた tick は外す）。
    if (player != nullptr && BossPierce::PassesThrough(boss))
        PlayerRules::PassThrough(*player, object.GetHandle().value, kPassThroughTicks);
    LeaveBodyTrail(frame);
    BossWaves::Step(frame);
    BossWaves::StepDeposits(boss);
    // 引爆は技が終わっても続く（刺した後、遠い団が爆ぜる前に後隙・次の技へ移る）ので、状態とは別に毎 tick 進める。
    BossDetonation::Step(frame);
    // 投げた火の玉も、技が終わっても・打ち切られても落ちきる。放射の火は着弾の輪と一緒に広げる。
    BossFireOrb::Fly(frame);
    // 規則の剣の向きは、この tick の状態が決まった後に 1 度だけ求める（見た目・記録が読む）。
    // 状態を進めた直後ではなくここに置く：被弾の処理（気絶・撃破）が状態を変えうるので、それを済ませた向きにする。
    boss.swordPose = BossPose::Target(boss);
    BossTransform::Apply(object, boss, intro, frame.shift, frame.final);
    Trace(boss, health);
    BossReachProbe::Step(frame);
}

} // namespace

namespace BossSystem {

void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, BossBrains& brains) {
    if (!IsPlaying(frame) || frame.fixedDt <= 0.0f || !HasBoss())
        return;
    if (!brains.attached) {
        brains.attached = true;
        brains.tree.Attach();
    }
    // プレイヤーのヒョウタンと砲撃を見る（吸い込み中か・捕まえられる空き・口・ボスが見る道具）。
    BossGourdSight sight = BossGourdLink::Sense();
    BossCatchHandoff caught;
    // 口へ引き込んでいる途中の斬撃・ナイフの数（ある間は、ヒョウタンが口の吸う力と見た目を保つ）。
    int pulling = 0;
    ComponentLookup::ForEachGame<Boss>([&](HIKARI::ObjectView object, Boss& boss) {
        BossIntro* intro = ComponentLookup::GameOnObject<BossIntro>(object);
        BossPhaseShift* shift = ComponentLookup::GameOnObject<BossPhaseShift>(object);
        FinalPhase* final = ComponentLookup::GameOnObject<FinalPhase>(object);
        FinalEnding* ending = ComponentLookup::GameOnObject<FinalEnding>(object);
        if (!boss.initialized)
            Initialize(world, object, boss, intro);
        // 技のクリップの刀の骨を、技の規則が使う前に読んでおく（クリップごとに初めての時だけ）。体の見た目が
        // 担いだ刀を逃がす骨は、読む前に偏移を外す。
        const BossBody* look = ComponentLookup::GameOnObject<BossBody>(object);
        BossAnimBody::PrepareSword(world, boss,
                                   look != nullptr ? std::string_view(look->animCarryBone) : std::string_view{});
        BossAnimBody::CheckAimFingerprints(boss);
        ++boss.tick;
        boss.clockSeconds += frame.fixedDt;
        boss.floatClock += frame.fixedDt;
        boss.fx.swordSmoke = false;
        boss.fx.bodySmokeRate = 0.0f;
        boss.glintFrames = std::max(0, boss.glintFrames - 1);
        IBossBrain& brain = BossTestBrain::Wants(boss) ? static_cast<IBossBrain&>(brains.test) : brains.tree;
        // 参照はクエリのコールバックの中だけで使うので、プレイヤー → 同じ物体の Damageable の順に入れ子で処理する。
        auto withHealth = [&](Player* player, Vec3 playerCenter, HIKARI::GameProjectObjectHandle playerObject) {
            BossFrame bossFrame{world,         boss,           player,           playerCenter, {},
                                frame.fixedDt, sight.inhaling, &sight.catchRoom, sight.mouth,  sight.hasMouth};
            bossFrame.playerObject = playerObject;
            bossFrame.intro = intro;
            bossFrame.shift = shift;
            bossFrame.final = final;
            bossFrame.ending = ending;
            StepBoss(bossFrame, object, ComponentLookup::GameOnObject<Damageable>(object), sight.gear, brain);
        };
        // プレイヤーは 1 人。いなくても体と斬撃は動く（当たる相手がいないだけ）。
        bool ran = false;
        ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView playerObject, Player& player) {
            HIKARI::GameProjectTransform transform{};
            if (ran || !playerObject.GetWorldTransform(transform))
                return;
            ran = true;
            withHealth(&player, transform.position, playerObject.GetHandle());
            BossLockTarget::Step(object, boss, player);
        });
        if (!ran)
            withHealth(nullptr, {}, {});
        // 吸い取った斬撃・ナイフの渡し分を、ボスごとに集めて空にする（渡すのは下でまとめて 1 回）。
        caught.smoke += boss.caught.smoke;
        caught.count += boss.caught.count;
        caught.fireCount += boss.caught.fireCount;
        caught.knifeCount += boss.caught.knifeCount;
        caught.bites += boss.caught.bites;
        caught.fireBites += boss.caught.fireBites;
        if (boss.caught.bites > 0)
            caught.bitePosition = boss.caught.bitePosition;
        boss.caught = {};
        for (const auto& wave : boss.waves) {
            if (!wave.active || !wave.captured)
                continue;
            ++pulling;
            caught.pull = std::max(caught.pull, Share(wave.pullFrame, wave.pullFrames));
        }
    });
    BossGourdLink::HandOff(caught, pulling);
}

void Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    // 演出を飛ばす入力を覚える（入力は Update で読み、固定 tick の BossIntro・BossPhaseShift が使う）。
    ComponentLookup::ForEachGame<Boss>([&](HIKARI::ObjectView object, Boss& boss) {
        if (!boss.initialized)
            return;
        // 登場の演出（同じ物体の登場の部品）。
        BossIntro* intro = ComponentLookup::GameOnObject<BossIntro>(object);
        if (BossIntroRules::Cinematic(intro) && !intro->introSkipAction.empty() &&
            GameSession::ReadAction(world.GetInput(), intro->introSkipAction).pressed)
            intro->state.skipRequested = true;
        // フェーズの変わり目の演出（同じ物体の変わり目の演出の部品。項目で飛ばせなくできる）。
        BossPhaseShift* shift = ComponentLookup::GameOnObject<BossPhaseShift>(object);
        if (BossPhaseShiftRules::Cinematic(shift) && shift->shiftSkippable && !shift->shiftSkipAction.empty() &&
            GameSession::ReadAction(world.GetInput(), shift->shiftSkipAction).pressed)
            shift->state.skipRequested = true;
        // 第 3 段階の入りの演出（演技の間だけ。項目で飛ばせなくできる）。
        FinalPhase* final = ComponentLookup::GameOnObject<FinalPhase>(object);
        if (FinalPhaseRules::Skippable(final) && final->finalSkippable && !final->finalSkipAction.empty() &&
            GameSession::ReadAction(world.GetInput(), final->finalSkipAction).pressed)
            final->state.skipRequested = true;
        // 第 3 段階の締めの演出：飛ばす入力を覚え、見た目の時計とこのフレームの舞台・プレイヤー・雲・ひょうたんを置く
        // （雲の見た目・プレイヤーの見た目が、このフレームのうちに読む）。
        FinalEnding* ending = ComponentLookup::GameOnObject<FinalEnding>(object);
        if (ending == nullptr)
            return;
        if (FinalEndingRules::HoldsPlayer(ending) && ending->endingSkippable && !ending->endingSkipAction.empty() &&
            GameSession::ReadAction(world.GetInput(), ending->endingSkipAction).pressed)
            ending->state.skipRequested = true;
        FinalEndingShow::Update(world, *ending, frame);
    });
}

void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame) || !HasBoss())
        return;
    size_t demand = 0;
    ComponentLookup::ForEachGame<Boss>([&](HIKARI::ObjectView object, Boss& boss) {
        if (!boss.initialized)
            return;
        WithLookParts(object, [&](const BossLookParts& parts) {
            BossVisuals::Update(world, boss, parts.body, parts.shift, frame.gameDt, frame.fixedInterpolationAlpha);
            // 第 3 段階の入りの演出の時計・最後のカメラの姿勢・プレイヤーのクリップ（体の見た目より先に進める：
            // 骨格の体のクリップと落下は、体の見た目がこの時計で決める）。
            if (parts.final != nullptr) {
                FinalPhaseShow::Update(world, *parts.final, frame.gameDt);
                // 島の上の戦いの暗さ（場の色）。
                FinalGloom::Update(world, *parts.final, frame.gameDt);
            }
            BossBodyVisuals::Update(world, object, boss, parts.body, parts.intro, parts.shift, frame.gameDt,
                                    frame.fixedInterpolationAlpha);
            // フェーズ 2 の場の色・火の粉・焦げた輪（体を出さないフレームも進める）。
            if (parts.body != nullptr)
                BossPhaseTwoField::Update(world, boss, *parts.body, parts.shift, frame.gameDt);
            BossFeedback::Update(world, object, boss, frame);
            // 演出の効果の手応え：登場だけの分（衝撃の輪・星・見得の張りつめを口へ書く）→
            // 登場と変わり目の演出の共通の分。
            if (parts.intro != nullptr)
                BossIntroEffects::SubmitFeedback(world, object, boss, BossBodySettingsOf(parts.body), *parts.intro,
                                                 frame.unscaledDt);
            BossCinematicFx::SubmitFeedback(world, object, boss, frame.unscaledDt);
            // 登場・変わり目の演出のカメラ（プレイヤーのカメラへ渡す）。
            if (parts.intro != nullptr)
                ComponentLookup::ForEachGame<Player>(
                    [&](HIKARI::ObjectView, Player& player) { BossIntroCamera::Update(*parts.intro, player); });
            if (parts.shift != nullptr)
                ComponentLookup::ForEachGame<Player>(
                    [&](HIKARI::ObjectView, Player& player) { BossPhaseShiftCamera::Update(*parts.shift, player); });
            if (parts.final != nullptr)
                ComponentLookup::ForEachGame<Player>(
                    [&](HIKARI::ObjectView, Player& player) {
                        FinalShowCamera::Update(*parts.final, player);
                        FinalCoilShow::Update(*parts.final, player, frame.gameDt, frame.fixedInterpolationAlpha);
                    });
            if (parts.ending != nullptr)
                FinalEndingShow::Late(world, *parts.ending, frame.gameDt);
            demand += BossVisuals::GetFluidDomainDemand(boss, parts.body);
        });
    });
    // 斬撃のエフェクトが使う流体域の分だけ、砲撃の炎の枠を譲ってもらう（毎フレーム入れ直す）。
    BossGourdLink::ReserveFluidDomains(demand);
}

void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    const float smokePerVolume = BossGourdLink::SmokePerVolume();
    ComponentLookup::ForEachGame<Boss>([&](HIKARI::ObjectView object, Boss& boss) {
        if (!boss.initialized)
            return;
        WithLookParts(object, [&](const BossLookParts& parts) {
            BossSmoke::Render(world, object, boss, parts.body, smokePerVolume);
            // 登場の黒い煙・落ちている兜の瞬き（同じ物体の登場の部品）。
            if (parts.intro != nullptr)
                BossIntroEffects::Render(world, object, boss, BossBodySettingsOf(parts.body), *parts.intro,
                                         frame.gameDt);
            // 島の上の戦いの暗さ（地を這う黒い煙と、島を包む霞の箱）。
            if (parts.final != nullptr)
                FinalGloom::Render(world, object, *parts.final);
        });
    });
}

void OnWorldDetached(HIKARI::WorldView& world) {
    ComponentLookup::ForEachGame<Boss>([&](HIKARI::ObjectView object, Boss& boss) {
        BossVisuals::Stop(world, boss);
        WithLookParts(object, [&](const BossLookParts& parts) {
            BossBodyVisuals::Stop(world, boss, parts.body, parts.shift);
            if (parts.body != nullptr)
                BossPhaseTwoField::Stop(world, *parts.body);
            if (parts.final != nullptr) {
                FinalPhaseShow::Stop(world, *parts.final);
                FinalGloom::Stop(world, object, *parts.final);
            }
            if (parts.ending != nullptr)
                FinalEndingShow::Stop(world, *parts.ending);
        });
        BossWaves::Clear(boss);
        BossDetonation::Clear(boss);
        BossFireOrb::Clear(boss);
    });
}

} // namespace BossSystem
} // namespace Project_TD2_2
