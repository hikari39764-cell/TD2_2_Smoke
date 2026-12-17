#include "SerpentGround.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "HIKARI/Project/ActionViews.h"
#include "../Burn/BurnField.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Common/GameSound.h"
#include "../Gourd/GourdRules.h"
#include "../Player/Feedback.h"
#include "../Player/PlayerRules.h"
#include "SerpentArena.h"
#include "SerpentAttacks.h"
#include "SerpentMotion.h"
#include "SerpentSway.h"

namespace Project_TD2_2::SerpentGround {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Add;
using VectorMath::Clamp01;
using VectorMath::Difference;
using VectorMath::Dot;
using VectorMath::Length;
using VectorMath::Lerp;
using VectorMath::Normalize;
using VectorMath::Scale;

constexpr float kTiny = 1e-4f;
const Vec3 kUp{0.0f, 1.0f, 0.0f};
// 地面を探す光線：この高さ上から、下へこの長さ。
constexpr float kProbeAbove = 40.0f;
constexpr float kProbeReach = 160.0f;
// プレイヤーの体の当たりの中心の、足もとからの高さ (m)。
constexpr float kBodyHeight = 1.0f;
// 雲の中で光る雷の、予兆の秒（すぐ光る）。
constexpr float kCloudFlashCharge = 0.04f;
// 体の光を、予備の終わりからこの秒で下げる。
constexpr float kChargeFallSeconds = 0.5f;
// 場に足す火球と煙の塊を出す高さ（地面から m。場の火の域は地面の上 3 m、霧の域は 4 m までしか無いので、低く出す）。
constexpr float kFireBlastLift = 0.3f;
constexpr float kSmokeBlastLift = 0.45f;
// 弾けた所から、煙が地を這って外へ広がる輪：始めの半径 (m)、広がり切るまでの秒、一度に足す塊の間の角（黄金角。順に
// 置くと、輪のどこも同じくらい濃くなる）。止まった所へ重ねて足すと、つるりとした白い球になって体を覆う。
constexpr float kSmokeRingStart = 0.8f;
constexpr float kSmokeRingSeconds = 0.9f;
constexpr float kSmokeRingTurn = 2.39996f;
// 突進の通り道の火球の大きさ（火球の半径に対する割合）。
constexpr float kDashBlastShare = 1.2f;
// 残した火の上へ始めに撒く燃料の塊の半径（火の半径に対する割合と、下限 m）。大きいと、つるりとした火の球になる。
constexpr float kKindleShare = 0.2f;
constexpr float kKindleMinimum = 0.4f;
// 落雷が落ちた所の、土くれ・揺らぎの大きさ（頭の叩きつけを 1 として）。
constexpr float kBoltSlamScale = 0.4f;
// 吹き飛ばされた時の飛び方（PlayerBlowShape：長さ F・高さ m・前の速さの寄り方・頂点と着地の時）。巨体に飛ばされた重さを、
// 地を滑る速さではなく、宙に浮く高さと長さで見せる。
constexpr PlayerBlowShape kBiteBlow{42, 1.7f, 1.7f, 0.34f, 0.72f};
constexpr PlayerBlowShape kDashBlow{48, 2.5f, 1.6f, 0.38f, 0.76f};
// 突進の体がそばを通る間の地鳴り：この距離で消える (m)。咆哮の地鳴りが消える距離 (m)。
constexpr float kDashTremorMeters = 26.0f;
constexpr float kRoarTremorMeters = 90.0f;
// 叩きつけの土くれ・煙・揺らぎの大きさ（頭の叩きつけを 1 として）：突進の通り道と、煙火弾の着弾。
constexpr float kDashSlamScale = 0.7f;
constexpr float kBombSlamScale = 0.35f;
// 咆哮：吠える瞬間に頭を突き出し切るまでの秒と行き過ぎる量、吠えている間の頭の震えの幅 (m) と 1 秒の回数。
constexpr float kRoarThrustSeconds = 0.25f;
constexpr float kRoarThrustOver = 0.6f;
constexpr float kRoarShakeMeters = 0.12f;
constexpr float kRoarShakeRate = 7.0f;
// 落雷が外れた時に、風圧を感じる距離（当たる半径に対する倍率）。
constexpr float kBoltNearShare = 4.0f;
// 煙の玉が現れて濃くなる秒（見た目と同じ）。
constexpr float kMistGrowSeconds = 0.25f;
// 噛みつきの構え：引き切る時に行き過ぎて戻る量（0 で行き過ぎない）、構えたまま止まる間にゆっくり引き続ける速さ
// (m/秒)、飛びかかる直前に震える秒・幅 (m)・1 秒の回数。
constexpr float kRearOvershoot = 0.9f;
constexpr float kHoldCreep = 0.7f;
constexpr float kTrembleSeconds = 0.28f;
constexpr float kTrembleMeters = 0.15f;
constexpr float kTrembleRate = 8.0f;
// 叩きつけて伏せた頭：もがき始めるまでの秒、もがきの 1 回のうち引いている割合と、戻される割合、引く間に頭を振る
// 1 秒の回数、戻された時の揺れの強さ、伏せている間の首の上へのたわみ。
constexpr float kStuckRestSeconds = 0.55f;
constexpr float kTugPullShare = 0.5f;
constexpr float kTugSnapShare = 0.14f;
constexpr float kTugWiggleRate = 2.6f;
constexpr float kTugTrauma = 0.14f;
constexpr float kStuckNeckLift = 1.0f;
// 叩きつけたあと頭が顎から伏せる：伏せきるまでの秒・行き過ぎる割合、伏せた頭の向きの下がり（水平 1 に対する下向き）、
// 地面に載った頭の口先の高さ（体の半径に対する割合。頭は地面に潜らない）。
constexpr float kStuckLieSeconds = 0.5f;
constexpr float kStuckLieOver = 1.7f;
constexpr float kStuckRestTilt = 0.08f;
constexpr float kHeadRestShare = 0.75f;
// 叩きつけた時、近くにいれば入れる短い止め (F) と、その距離（揺れが届く距離に対する割合）。
constexpr int kSlamStopFrames = 7;
constexpr float kSlamStopShare = 0.6f;
// 引き抜く頭：行き過ぎて戻る量、上へ抜け終わる所と後ろへ引き始める所（引き抜く秒に対する割合。先に上へ抜けて
// から後ろへ引くので、弧を描く）、抜けた時の揺れの強さ、頭を振る 1 秒の回数。
constexpr float kFreeOvershoot = 0.6f;
constexpr float kFreeRiseShare = 0.8f;
constexpr float kFreeBackDelay = 0.2f;
// 刺さった勢いが尾へ伝わる波の幅（頭に当たった時の波に対する倍率）。
constexpr float kStuckRippleScale = 2.2f;
constexpr float kFreeTrauma = 0.3f;
constexpr float kShakeRate = 2.1f;
// ブレス：引き切る時に行き過ぎる量、吸う間に空を仰ぐ傾き（水平 1 に対する上）、空を仰ぎ切る所と払い始めの向きへ
// 向け始める所（予備の秒に対する割合）、構えた首の上へのたわみと横へのたわみ、吐き始めに頭を突き出す秒と行き過ぎる量。
constexpr float kBreathRearOver = 0.5f;
constexpr float kBreathSkyTilt = 0.6f;
constexpr float kBreathSkyShare = 0.5f;
constexpr float kBreathAimFrom = 0.7f;
constexpr float kBreathNeckLift = 1.1f;
constexpr float kBreathNeckSide = 0.35f;
constexpr float kBreathSnapSeconds = 0.3f;
constexpr float kBreathSnapOver = 0.5f;
// 吐いている強さを上げ切る秒と、吐き終えてから下げ切る秒。
constexpr float kBreathOnSeconds = 0.2f;
// 吐いた煙を着ける所の、口からの水平の距離の下限 (m)。
constexpr float kBreathTouchMin = 16.0f;
constexpr float kBreathOffSeconds = 0.5f;
// 体じゅうの火（突進）を上げる秒と下げる秒。
constexpr float kSurgeInSeconds = 0.3f;
constexpr float kSurgeOutSeconds = 0.8f;
// 突進：溜めのうち頭を引いている割合（残りは引き切ったまま見据える）、飛び出した時の揺れの強さ（そばで）、地面
// すれすれへ降りる時定数（秒）、通り過ぎた後に外周を回る高さへ上がる時定数（秒）、地面すれすれと見なす高さの幅 (m)。
constexpr float kDashRearShare = 0.7f;
constexpr float kDashLaunchTrauma = 0.5f;
constexpr float kDashDropSeconds = 0.2f;
constexpr float kDashExitSeconds = 0.5f;
constexpr float kDashLowBand = 1.5f;
// 吐き切った頭：落ちる秒、伏せた頭の下向きの傾き（水平 1 に対する下）、落ちた時の揺れの強さと体を伝う波の幅、伏せて
// いる間の首のたわみ、息づかいの幅 (m) と 1 秒の回数、終わりに頭を起こす秒と高さ (m)。
constexpr float kBreathFallSeconds = 0.7f;
constexpr float kBreathSagTilt = 0.22f;
constexpr float kBreathLandTrauma = 0.4f;
constexpr float kBreathLandRipple = 1.4f;
constexpr float kBreathSagNeckLift = 0.7f;
constexpr float kBreathBobMeters = 0.3f;
constexpr float kBreathBobRate = 0.8f;
constexpr float kBreathRiseSeconds = 0.6f;
constexpr float kBreathRiseMeters = 3.0f;
// 煙弾を吐いた瞬間に、口の火を強めておく秒。外周を回りながら技を出している間の、頭の火の強さ。
constexpr float kThrowFlareSeconds = 0.35f;
constexpr float kCircleAttackFire = 0.72f;
// 体に触れた当たりを見るのは、頭がこれより速く動いている時だけ (m/秒。止まった体は押さない)。
constexpr float kContactMinSpeed = 5.0f;
// 体の太さを尾へ向かって細くする割合（尾の先で、頭の後ろの太さのこの割合）。
constexpr float kTailShare = 0.4f;
// 手応えのヒットストップの出どころと優先度（プレイヤーの食らいより少し強い）。
constexpr uint64_t kStopSource = 0x5444325303ull;
constexpr int kStopPriority = 322;
// 地を走る雷：火花の高さ（地面から。m）と、当たりを見る高さの幅 (m)、火花の横のぶれ (m)。
constexpr float kRunnerLift = 0.4f;
constexpr float kRunnerHitHeight = 2.5f;
constexpr float kRunnerJitter = 0.7f;
// 逆吸いで口へ引かれる煙の筋：出す所の、プレイヤーのまわりの広さ (m)、口まで飛ぶ秒、吸い込みの強さを上げ下げする秒。
constexpr float kInhaleSpread = 6.0f;
constexpr float kInhaleFlightSeconds = 0.9f;
constexpr float kInhaleFadeSeconds = 0.3f;
// 噛みつきが当たった後、刺さっている間と滑り始めは、体の当たりを入れない（刺さる秒に足す秒）。
constexpr float kBittenContactGrace = 1.5f;
// 寄る動きの秒を、遠くから始めた時に延ばす上限（秒）と、着くまでの見積もりに足す秒。
constexpr float kApproachLimitMax = 8.0f;
constexpr float kApproachSlack = 0.8f;
// 巻き付いた後、輪の内で止まる・滑り終える所：輪からこの距離だけ内 (m)。
// 壁が 1 フレームに押し返す長さの上限（m）。走り・転がりより速いが、遠くから一瞬で飛ばしはしない。
constexpr float kWallPushPerFrame = 0.6f;
constexpr float kCoilEdgeInside = 3.0f;

// ---- 乱数・記録

float Random01(SerpentGroundRuntime& ground) {
    ground.random = ground.random * 1664525u + 1013904223u;
    return static_cast<float>((ground.random >> 8) & 0xFFFFFFu) / static_cast<float>(0x1000000u);
}

float RandomRange(SerpentGroundRuntime& ground, float low, float high) { return Lerp(low, high, Random01(ground)); }

int RandomCount(SerpentGroundRuntime& ground, int low, int high) {
    const int a = std::min(low, high);
    const int b = std::max(low, high);
    return a + std::min(static_cast<int>(Random01(ground) * static_cast<float>(b - a + 1)), b - a);
}

void Log(const char* what, uint64_t tick, Vec3 at, const char* extra) {
    GameLog::InfoBounded<320>("Serpent", "Ground%s tick=%llu at=(%.2f,%.2f,%.2f) %s", what,
                              static_cast<unsigned long long>(tick), static_cast<double>(at.x),
                              static_cast<double>(at.y), static_cast<double>(at.z), extra);
}

Vec3 Flat(Vec3 value) { return {value.x, 0.0f, value.z}; }

// 島の縁（巻き付いた後は輪）までの、中心からの距離 (m)。
float EdgeRadius(const Serpent& serpent) {
    return serpent.arena.coiled ? serpent.coilRadius : serpent.arenaEdgeMeters;
}

// 寄る動きの秒の上限：ふだんは base 秒、遠くから始めた時は、speed で届く秒まで延ばす。
float ApproachLimit(float distance, float speed, float base) {
    return std::clamp(distance / std::max(speed, 1.0f) + kApproachSlack, std::max(base, 0.1f), kApproachLimitMax);
}

// ---- 地面とプレイヤー

// xz の所の地面の高さ（見つからなければ fallback）。
float GroundAt(HIKARI::WorldView& world, const SerpentPlayerView& view, float x, float z, float above,
               float fallback) {
    HIKARI::GameProjectPhysicsRaycastQuery query{};
    query.origin = {x, above + kProbeAbove, z};
    query.direction = {0.0f, -1.0f, 0.0f};
    query.maxDistance = kProbeReach;
    query.filter.includeTriggers = 0;
    query.filter.ignoredObjectHandle = view.object.value;
    HIKARI::GameProjectPhysicsHit hit{};
    if (world.GetPhysicsQueries().Raycast(query, hit) && std::isfinite(hit.position.y))
        return hit.position.y;
    return fallback;
}

// プレイヤーの足もと（地面に立っていれば地面、そうでなければ体の位置）。
Vec3 Feet(HIKARI::WorldView& world, const SerpentPlayerView& view) {
    Vec3 feet = view.center;
    const float ground = GroundAt(world, view, feet.x, feet.z, feet.y, feet.y);
    if (ground <= feet.y + 0.5f && ground >= feet.y - 3.0f)
        feet.y = ground;
    return feet;
}

Vec3 BodyOf(const SerpentPlayerView& view) { return Add(view.center, Vec3{0.0f, kBodyHeight, 0.0f}); }

// 当てる：from から押し出す向き（水平）で。無敵・倒れている間は通らない。
bool Hurt(const SerpentPlayerView& view, float damage, Vec3 from, PlayerDamageKind kind, float knockback) {
    if (view.player == nullptr || damage <= 0.0f)
        return false;
    if (view.riding)
        return PlayerRules::ApplyRideDamage(*view.player, damage);
    const Vec3 push = Normalize(Flat(Difference(view.center, from)), Vec3{0.0f, 0.0f, 1.0f});
    return PlayerRules::ApplyDamage(*view.player, damage, push, kind, knockback);
}

// 技が当たったことを、見た目（画面・カメラ・振動）へ知らせる。at は打った所、push は押された向き。
void NoteBlow(Serpent& serpent, SerpentBlow kind, Vec3 at, Vec3 push) {
    SerpentState& state = serpent.state;
    ++state.blowSerial;
    state.blowKind = kind;
    state.blowAt = at;
    state.blowPush = Normalize(push, Vec3{0.0f, 0.0f, 1.0f});
}

// 打った所 at から、プレイヤーを押す水平の向き。
Vec3 PushFrom(const SerpentPlayerView& view, Vec3 at) {
    return Normalize(Flat(Difference(view.center, at)), Vec3{0.0f, 0.0f, 1.0f});
}

// 当たらずに、at をかすめた（近いほど強い。reach m で 0）。
void NoteNear(Serpent& serpent, const SerpentPlayerView& view, Vec3 at, float reach) {
    if (view.player == nullptr)
        return;
    const float near = 1.0f - Clamp01(Length(Flat(Difference(view.center, at))) / std::max(reach, 1.0f));
    if (near <= 0.0f)
        return;
    SerpentState& state = serpent.state;
    ++state.nearSerial;
    state.nearPower = near;
    state.nearAt = at;
}

HIKARI::Vec3 SoundAt(Vec3 at) { return {at.x, at.y, at.z}; }

// 吸い込みの扇の中か（追跡戦と同じ広さ）。ひょうたんが満ちていれば吸えない。
bool CanCatch(const Serpent& serpent, const SerpentPlayerView& view, Vec3 position) {
    if (view.gourd == nullptr || !GourdRules::IsAbsorbing(*view.gourd) || !GourdRules::HasRoomToAbsorb(*view.gourd))
        return false;
    return SerpentAttacks::InCatchFan(serpent, *view.gourd, position);
}

float HeadDistance(const Serpent& serpent, const SerpentPlayerView& view) {
    return Length(Flat(Difference(view.center, SerpentArena::FaceCenter(serpent))));
}

// 口先か、見えている頭の真ん中が、プレイヤーの体から radius の中にあるか（飛びかかる頭・突進する頭の当たり）。
bool HeadTouches(const Serpent& serpent, const SerpentPlayerView& view, float radius) {
    const Vec3 body = BodyOf(view);
    return Length(Difference(body, SerpentArena::Snout(serpent))) <= radius ||
           Length(Difference(body, SerpentArena::FaceCenter(serpent))) <= radius;
}

// ---- 場に足す煙と火（燃える地面・場の火の域・場の霧の域。島の真ん中の 88 m 四方の中にだけ残る）

// at で起きた衝撃で、近くにいるプレイヤーほど強く揺らす（reach m で 0）。
void ImpactAt(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, Vec3 at, float trauma,
              float reach) {
    if (view.player == nullptr)
        return;
    const float near = 1.0f - Clamp01(Length(Difference(view.center, at)) / std::max(reach, 1.0f));
    if (near > 0.0f)
        Impact(world, serpent, trauma * near, 0);
}

// 煙の塊を 1 つ、弾けた所から外へ広がる輪の上へ足す（地を這う煙。場の霧が濃くなる）。
void AddHaze(HIKARI::WorldView& world, Serpent& serpent, SerpentGroundFireSpot& spot) {
    const float u = Clamp01(spot.age / kSmokeRingSeconds);
    const float out =
        Lerp(kSmokeRingStart, std::max(serpent.groundSmokeReach, kSmokeRingStart), VectorMath::EaseOut(u));
    const float angle = kSmokeRingTurn * static_cast<float>(spot.puffs++);
    BurnFieldAccess::AddBlast(world,
                              Add(spot.position, Vec3{std::cos(angle) * out, kSmokeBlastLift, std::sin(angle) * out}),
                              std::max(serpent.groundSmokeRadius, 0.3f), BurnBlastKind::Haze);
}

// at の地面に火を残し（poolRadius が 0 なら残さない）、火球と煙の塊を出す所を始める。big は大きな火球（頭の叩きつけ）。
// smoke なら、煙の輪も広げる。
void Ignite(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, Vec3 at, float poolRadius,
            float poolSeconds, float blastRadius, bool big, bool smoke) {
    // 火球と煙は、本当の地面の高さから出す（場の火の域は、地面の上 3 m までしか無い。高い所から出すと、域の天井で切れる）。
    at.y = GroundAt(world, view, at.x, at.z, at.y, at.y);
    if (poolRadius > 0.0f && poolSeconds > 0.0f)
        BurnFieldAccess::PaintDisc(world, at, poolRadius, poolSeconds);
    SerpentGroundRuntime& ground = serpent.ground;
    // 空きが無ければ、いちばん古い所を使い回す。
    SerpentGroundFireSpot* spot = &ground.fireSpots[0];
    for (SerpentGroundFireSpot& candidate : ground.fireSpots) {
        if (!candidate.active) {
            spot = &candidate;
            break;
        }
        if (candidate.age > spot->age)
            spot = &candidate;
    }
    *spot = {};
    spot->active = true;
    spot->position = at;
    spot->radius = std::max(blastRadius, 0.3f);
    spot->pool = poolRadius > 0.0f && poolSeconds > 0.0f ? poolRadius : 0.0f;
    spot->smoke = smoke;
    spot->big = big;
}

// 火球と煙の塊を出し続ける：始めの短い間は毎 tick 燃料を足し（火球）、残した火の上へも燃料を撒き（火がすぐ立つ）、
// その後もしばらく、まわりへ煙の塊を足す（場の霧が濃くなり、吸える）。
void StepFireSpots(HIKARI::WorldView& world, Serpent& serpent, float dt) {
    SerpentGroundRuntime& ground = serpent.ground;
    const float blastSeconds = std::max(serpent.groundFireBlastSeconds, 0.0f);
    const float fillSeconds = std::max(serpent.groundFireFillSeconds, 0.0f);
    const float smokeSeconds = std::max(serpent.groundSmokeSeconds, 0.0f);
    const float gap = std::max(serpent.groundSmokeGapSeconds, 0.05f);
    const Vec3 lift{0.0f, kFireBlastLift, 0.0f};
    for (SerpentGroundFireSpot& spot : ground.fireSpots) {
        if (!spot.active)
            continue;
        if (spot.age <= blastSeconds)
            BurnFieldAccess::AddBlast(world, Add(spot.position, lift), spot.radius,
                                      spot.big ? BurnBlastKind::Burst : BurnBlastKind::Hit);
        if (spot.pool > 0.0f && spot.age <= fillSeconds) {
            const float angle = RandomRange(ground, 0.0f, VectorMath::kTau);
            const float out = spot.pool * 0.8f * std::sqrt(Random01(ground));
            BurnFieldAccess::AddBlast(
                world, Add(Add(spot.position, lift), Vec3{std::cos(angle) * out, 0.0f, std::sin(angle) * out}),
                std::max(spot.pool * kKindleShare, kKindleMinimum), BurnBlastKind::Kindle);
        }
        spot.clock -= dt;
        if (spot.smoke && spot.age <= smokeSeconds && spot.clock <= 0.0f) {
            spot.clock += gap;
            AddHaze(world, serpent, spot);
        }
        spot.age += dt;
        if (spot.age > std::max(blastSeconds, std::max(fillSeconds, smokeSeconds)))
            spot.active = false;
    }
}

// 煙火弾が地面で弾けた所：火を残し、火球を上げ、煙を地に這わせ、土くれと揺らぎを出し、近くなら揺らす。体に当たって弾けた
// 時（direct）は、揺らすだけ：足もとへ火球と煙を足すと、のけぞっている体が煙の球に埋もれて、何を受けたか見えない
// （弾ける炎は、玉の見た目の側が、当たった所に出す）。
void LandBomb(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, Vec3 at, bool direct) {
    SerpentState& state = serpent.state;
    GameSound::PlayAt(Se::BossBombardmentImpact, SoundAt(at));
    if (!direct) {
        Ignite(world, serpent, view, at, serpent.groundMistPoolRadius, serpent.groundMistPoolSeconds,
               serpent.groundFireBlastRadius, false, true);
        ++state.slamSerial;
        state.slamAt = {at.x, GroundAt(world, view, at.x, at.z, at.y, at.y), at.z};
        state.slamScale = kBombSlamScale;
    }
    ImpactAt(world, serpent, view, at, serpent.groundMistTrauma, serpent.groundMistTraumaMeters);
}

// ---- 落雷

void StartBolts(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    const Vec3 feet = Feet(world, view);
    const float call = std::max(serpent.groundBoltCallSeconds, 0.05f);
    const float leader = std::max(serpent.groundBoltLeaderSeconds, 0.02f);
    // 列の中心：プレイヤーのいる所を、動く先へ寄せた所。列の向き：動いていれば動く向き（まっすぐ走り抜けても外れない。
    // 横へ出ればよけられる）、止まっていれば頭からプレイヤーへの向き。
    const Vec3 moving = Flat(view.velocity);
    const float speed = Length(moving);
    const Vec3 center = Add(feet, Scale(moving, std::clamp(serpent.groundBoltLead, 0.0f, 1.0f) * (call + leader)));
    const Vec3 fromHead = Normalize(Flat(Difference(feet, serpent.state.headPosition)), Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 along = speed > 1.0f ? Scale(moving, 1.0f / speed) : fromHead;
    const int count = RandomCount(ground, serpent.groundBoltCountMin, serpent.groundBoltCountMax);
    const float spacing = std::max(serpent.groundBoltSpacing, 0.5f);
    // 頭に近い端から遠い端へ、続けて落ちる。
    const float sign = Dot(along, fromHead) >= 0.0f ? 1.0f : -1.0f;
    int made = 0;
    for (size_t slot = 0; slot < kSerpentGroundStrikeCapacity && made < count; ++slot) {
        SerpentGroundStrike& strike = ground.strikes[slot];
        if (strike.active)
            continue;
        // 真ん中の 1 本が、ちょうど狙った所へ落ちる（本数が偶数でも、止まっていれば当たる）。
        const float offset = sign * static_cast<float>(made - (count - 1) / 2) * spacing;
        Vec3 target = Add(center, Scale(along, offset));
        target.y = GroundAt(world, view, target.x, target.z, feet.y, feet.y);
        strike = {};
        strike.active = true;
        strike.source = SerpentStrikeSource::Row;
        strike.target = target;
        const Vec3 drift{RandomRange(ground, -8.0f, 8.0f), 0.0f, RandomRange(ground, -8.0f, 8.0f)};
        strike.origin = Add(Add(target, drift), Vec3{0.0f, std::max(serpent.groundBoltHeight, 1.0f), 0.0f});
        strike.delay = call + static_cast<float>(made) * std::max(serpent.groundBoltGapSeconds, 0.0f);
        strike.strikeIn = leader;
        ++made;
    }
    ground.cloudLeft = call;
    ground.cloudClock = 0.0f;
    ground.cloudAt = Add(center, Vec3{0.0f, std::max(serpent.groundBoltHeight, 1.0f), 0.0f});
    char extra[160]{};
    std::snprintf(extra, sizeof(extra), "count=%d along=(%.2f,%.2f) moving=%.2f call=%.2f", made,
                  static_cast<double>(along.x), static_cast<double>(along.z), static_cast<double>(speed),
                  static_cast<double>(call));
    Log("BoltsCall", tick, center, extra);
}

// 予備の間：雲の中で、落ちない雷をときどき光らせる。
void StepCloud(Serpent& serpent, float dt, uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    if (ground.cloudLeft <= 0.0f)
        return;
    const int flashes = std::max(serpent.groundCloudFlashes, 0);
    // 光る長さ（始めに決めた秒。落雷と追う雷で違う）。
    const float call = std::max(ground.cloudLeft + ground.cloudClock, 0.05f);
    const float before = ground.cloudClock;
    ground.cloudClock += dt;
    ground.cloudLeft -= dt;
    for (int index = 0; index < flashes; ++index) {
        // 予備の後ろほど詰まる（雲の中の光が速くなる）。
        const float at = call * std::sqrt((static_cast<float>(index) + 0.5f) / static_cast<float>(flashes)) * 0.95f;
        if (at < before || at >= ground.cloudClock)
            continue;
        const float half = 0.5f * std::max(serpent.groundCloudSpread, 1.0f);
        const float angle = RandomRange(ground, 0.0f, VectorMath::kTau);
        const Vec3 axis{std::cos(angle), 0.0f, std::sin(angle)};
        const Vec3 shift{RandomRange(ground, -half, half), RandomRange(ground, -3.0f, 3.0f),
                         RandomRange(ground, -half, half)};
        const Vec3 middle = Add(ground.cloudAt, shift);
        if (SerpentAttacks::AddShowBolt(serpent, Add(middle, Scale(axis, -half)),
                                        Add(middle, Add(Scale(axis, half), Vec3{0.0f, -RandomRange(ground, 2.0f, 8.0f), 0.0f})),
                                        0.0f, kCloudFlashCharge, tick))
            SerpentAttacks::MarkQuiet(serpent, serpent.attack.serial);
    }
}

float StrikeRadius(const Serpent& serpent, const SerpentGroundStrike& strike) {
    return strike.source == SerpentStrikeSource::Chase ? serpent.chaseHitRadius : serpent.groundBoltHitRadius;
}

float StrikeDamage(const Serpent& serpent, const SerpentGroundStrike& strike) {
    switch (strike.source) {
    case SerpentStrikeSource::Chase: return serpent.chaseDamage;
    case SerpentStrikeSource::Wall: return serpent.coilWallBoltDamage;
    default: return serpent.groundBoltDamage;
    }
}

void StepStrikes(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    for (SerpentGroundStrike& strike : ground.strikes) {
        if (!strike.active)
            continue;
        if (!strike.leader) {
            strike.delay -= dt;
            if (strike.delay > 0.0f)
                continue;
            // 追う雷：光る時に、その時プレイヤーのいる所へ向け直す（光ってから落ちるまでに動けばよけられる）。
            if (strike.source == SerpentStrikeSource::Chase && view.player != nullptr) {
                const Vec3 feet = Feet(world, view);
                const Vec3 drift{RandomRange(ground, -6.0f, 6.0f), 0.0f, RandomRange(ground, -6.0f, 6.0f)};
                strike.target = feet;
                strike.origin = Add(Add(feet, drift), Vec3{0.0f, std::max(serpent.groundBoltHeight, 1.0f), 0.0f});
                ++ground.chaseFired;
            }
            // 先導：雲（壁）から落ちる所へ伸びる（見た目の雷。落ちた tick の当たりは、ここで見る）。
            strike.leader = true;
            (void)SerpentAttacks::AddShowBolt(serpent, strike.origin, strike.target,
                                              std::max(serpent.groundBoltBurst, 0.0f), strike.strikeIn, tick);
            // 前触れ：落ちる所の地面が、落ちるまで明滅する。
            ++serpent.state.warnSerial;
            serpent.state.warnAt = {strike.target.x,
                                    GroundAt(world, view, strike.target.x, strike.target.z, strike.target.y, strike.target.y),
                                    strike.target.z};
            serpent.state.warnSeconds = strike.strikeIn;
            if (strike.source == SerpentStrikeSource::Row)
                ++ground.boltsFired;
            if (strike.source == SerpentStrikeSource::Wall)
                ++ground.wallBolts;
            continue;
        }
        strike.strikeIn -= dt;
        if (strike.strikeIn > kTiny)
            continue;
        strike.active = false;
        // 落ちた所：土くれと揺らぎを上げ、近ければ揺らし、小さい火を残す（落ちたことが、地面でも分かる）。
        {
            const Vec3 struck{strike.target.x,
                              GroundAt(world, view, strike.target.x, strike.target.z, strike.target.y, strike.target.y),
                              strike.target.z};
            ++serpent.state.slamSerial;
            serpent.state.slamAt = struck;
            serpent.state.slamScale = kBoltSlamScale;
            ImpactAt(world, serpent, view, struck, serpent.chaseTrauma, serpent.chaseTraumaMeters);
            // 火球は上げない（雷の足もとに橙の球が残ると、雷に見えない）。小さい火だけを残す。
            if (serpent.chasePoolRadius > 0.0f)
                BurnFieldAccess::PaintDisc(world, struck, serpent.chasePoolRadius, serpent.chasePoolSeconds);
        }
        const float radius = StrikeRadius(serpent, strike);
        const float miss = view.player != nullptr ? Length(Flat(Difference(view.center, strike.target))) : -1.0f;
        const bool hit = view.player != nullptr && miss <= radius &&
                         Hurt(view, StrikeDamage(serpent, strike), strike.target, PlayerDamageKind::Stagger, 0.0f);
        if (hit) {
            NoteBlow(serpent, SerpentBlow::Bolt, BodyOf(view), Vec3{0.0f, -1.0f, 0.0f});
            Impact(world, serpent, 0.0f, serpent.feelBoltStopFrames);
        } else {
            NoteNear(serpent, view, strike.target, radius * kBoltNearShare);
        }
        const char* name = "BoltStrike";
        if (strike.source == SerpentStrikeSource::Row && hit)
            ++ground.boltsHit;
        if (strike.source == SerpentStrikeSource::Chase) {
            name = "ChaseStrike";
            if (hit)
                ++ground.chaseHit;
        }
        if (strike.source == SerpentStrikeSource::Wall) {
            name = "WallStrike";
            if (hit)
                ++ground.wallBoltsHit;
        }
        char extra[160]{};
        std::snprintf(extra, sizeof(extra), "hit=%d miss=%.2f radius=%.2f invulnerable=%d health=%.1f",
                      static_cast<int>(hit), static_cast<double>(miss), static_cast<double>(radius),
                      static_cast<int>(view.player != nullptr && PlayerRules::IsInvulnerable(*view.player)),
                      static_cast<double>(view.player != nullptr ? PlayerRules::GetHealth(*view.player) : -1.0f));
        Log(name, tick, strike.target, extra);
    }
}

// 技の落雷（落雷の列・追う雷）が残っているか（壁の雷は技に数えない）。
bool StrikesPending(const SerpentGroundRuntime& ground) {
    for (const SerpentGroundStrike& strike : ground.strikes)
        if (strike.active && strike.source != SerpentStrikeSource::Wall)
            return true;
    return ground.cloudLeft > 0.0f;
}

// 空いている落雷の枠（無ければ -1）。
int FreeStrike(const SerpentGroundRuntime& ground) {
    for (size_t slot = 0; slot < kSerpentGroundStrikeCapacity; ++slot)
        if (!ground.strikes[slot].active)
            return static_cast<int>(slot);
    return -1;
}

// ---- 煙の玉

int FreeMist(const Serpent& serpent) {
    for (size_t slot = 0; slot < kSerpentMistCapacity; ++slot)
        if (serpent.state.mists[slot].phase == SerpentMistPhase::None)
            return static_cast<int>(slot);
    return -1;
}

// 口の前（口先から groundMistMouth 先）。
Vec3 Mouth(const Serpent& serpent) {
    return Add(SerpentArena::Snout(serpent),
               Scale(Normalize(FaceForward(serpent.state), serpent.state.headForward),
                     std::max(serpent.groundMistMouth, 0.0f)));
}

void EnterMist(SerpentMist& mist, SerpentMistPhase phase) {
    mist.phase = phase;
    mist.phaseSeconds = 0.0f;
}

// 口の前に、次に吐く玉を溜め始める（喉のふくらみ）。
bool HoldMist(Serpent& serpent) {
    const int slot = FreeMist(serpent);
    if (slot < 0)
        return false;
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentMist& mist = serpent.state.mists[slot];
    mist = {};
    mist.phase = SerpentMistPhase::Fly;
    mist.position = Mouth(serpent);
    mist.radius = 0.0f;
    mist.serial = ++ground.mistSerial + 0x40000000u;
    ground.mists[slot] = {};
    ground.mists[slot].kind = SerpentGroundMistKind::Held;
    return true;
}

int HeldSlot(const Serpent& serpent) {
    for (size_t slot = 0; slot < kSerpentMistCapacity; ++slot)
        if (serpent.ground.mists[slot].kind == SerpentGroundMistKind::Held &&
            serpent.state.mists[slot].phase == SerpentMistPhase::Fly)
            return static_cast<int>(slot);
    return -1;
}

void StartMists(Serpent& serpent, uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    ground.mistsLeft = RandomCount(ground, serpent.groundMistCountMin, serpent.groundMistCountMax);
    ground.mistClock = std::max(serpent.groundMistSwellSeconds, 0.05f);
    (void)HoldMist(serpent);
    char extra[64]{};
    std::snprintf(extra, sizeof(extra), "count=%d swell=%.2f", ground.mistsLeft, static_cast<double>(ground.mistClock));
    Log("MistsCall", tick, Mouth(serpent), extra);
}

// 溜めていた玉を、プレイヤーのいた所（動く先へ寄せ、まわりへばらつかせた所）へ吐く。
void Throw(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, int slot, uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentMist& mist = serpent.state.mists[slot];
    SerpentGroundMistPlan& plan = ground.mists[slot];
    const Vec3 feet = Feet(world, view);
    // 遠くから吐く時は飛ぶ秒を延ばす（玉が速すぎない）。
    const float flight = std::clamp(Length(Difference(feet, mist.position)) / std::max(serpent.groundMistMaxSpeed, 1.0f),
                                    std::max(serpent.groundMistFlightSeconds, 0.1f), 4.0f);
    const float spread = std::max(serpent.groundMistSpread, 0.0f) * std::sqrt(Random01(ground));
    const float angle = RandomRange(ground, 0.0f, VectorMath::kTau);
    Vec3 to = Add(feet, Scale(Flat(view.velocity), std::clamp(serpent.groundMistLead, 0.0f, 1.0f) * flight));
    to = Add(to, Vec3{spread * std::cos(angle), 0.0f, spread * std::sin(angle)});
    to.y = GroundAt(world, view, to.x, to.z, feet.y, feet.y) + 0.5f * std::max(serpent.groundMistRadius, 0.3f);
    plan.kind = SerpentGroundMistKind::Arc;
    plan.from = mist.position;
    plan.to = to;
    plan.seconds = 0.0f;
    plan.flight = flight;
    plan.arc = std::max(serpent.groundMistArcHeight, 0.0f);
    mist.radius = std::max(serpent.groundMistRadius, 0.3f);
    ++ground.mistsThrown;
    // 吐いた反動：頭が、吐いた向きの逆へのけぞり、体へ波が伝わる。口の火が一瞬噴く。
    SerpentSway::Kick(serpent, to);
    ground.flareLeft = kThrowFlareSeconds;
    char extra[96]{};
    std::snprintf(extra, sizeof(extra), "slot=%d to=(%.2f,%.2f,%.2f) flight=%.2f", slot, static_cast<double>(to.x),
                  static_cast<double>(to.y), static_cast<double>(to.z), static_cast<double>(flight));
    Log("MistThrow", tick, plan.from, extra);
    GameSound::PlayAt(Se::BossBombardmentShot, SoundAt(plan.from));
}

void StepMistAttack(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt,
                    uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    if (ground.mistsLeft <= 0)
        return;
    ground.mistClock -= dt;
    if (ground.mistClock > 0.0f)
        return;
    const int held = HeldSlot(serpent);
    if (held >= 0 && view.player != nullptr)
        Throw(world, serpent, view, held, tick);
    --ground.mistsLeft;
    if (ground.mistsLeft > 0) {
        ground.mistClock = std::max(serpent.groundMistGapSeconds, 0.05f);
        (void)HoldMist(serpent);
    }
}

void Absorb(Serpent& serpent, SerpentMist& mist, const SerpentPlayerView& view, float smoke, uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    float added = 0.0f;
    if (view.gourd != nullptr) {
        added = GourdRules::AddSmoke(*view.gourd, smoke);
        GourdRules::NotifyCatch(*view.gourd, 1, false, smoke < serpent.groundMistSmoke);
    }
    ground.smokeGiven += added;
    ++ground.mistsAbsorbed;
    EnterMist(mist, SerpentMistPhase::Absorbed);
    char extra[96]{};
    std::snprintf(extra, sizeof(extra), "added=%.2f smoke=%.2f", static_cast<double>(added),
                  static_cast<double>(view.gourd != nullptr ? GourdRules::GetSmoke(*view.gourd) : -1.0f));
    Log("MistAbsorbed", tick, mist.position, extra);
}

// 飛ぶ・漂う玉の 1 tick。
void StepMistSlot(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, size_t slot, float dt,
                  uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentMist& mist = serpent.state.mists[slot];
    SerpentGroundMistPlan& plan = ground.mists[slot];
    const Vec3 before = mist.position;
    switch (plan.kind) {
    case SerpentGroundMistKind::Held: {
        // 口の前でふくらむ（頭と一緒に動く）。
        const float swell = Clamp01(mist.phaseSeconds / std::max(serpent.groundMistSwellSeconds, 0.05f));
        mist.position = Mouth(serpent);
        mist.radius = std::max(serpent.groundMistRadius, 0.3f) * Lerp(0.35f, 1.0f, VectorMath::Smoothstep(swell));
        break;
    }
    case SerpentGroundMistKind::Arc: {
        plan.seconds += dt;
        const float s = Clamp01(plan.seconds / plan.flight);
        mist.position = Add(Lerp(plan.from, plan.to, s), Vec3{0.0f, 4.0f * plan.arc * s * (1.0f - s), 0.0f});
        break;
    }
    case SerpentGroundMistKind::Inhale: {
        // 逆吸い：口へ速まりながら引かれ、細くなって口に消える（見た目だけ）。
        plan.seconds += dt;
        const float s = Clamp01(plan.seconds / std::max(plan.flight, 0.05f));
        mist.position = Lerp(plan.from, Mouth(serpent), s * s);
        mist.radius = std::max(serpent.breathPuffRadius, 0.3f) * Lerp(0.9f, 0.3f, s);
        if (dt > 0.0f)
            mist.velocity = Scale(Difference(mist.position, before), 1.0f / dt);
        if (s >= 1.0f)
            EnterMist(mist, SerpentMistPhase::Absorbed);
        return;
    }
    default: return;
    }
    if (dt > 0.0f)
        mist.velocity = Scale(Difference(mist.position, before), 1.0f / dt);
    if (plan.kind == SerpentGroundMistKind::Held)
        return;
    // 吸い込みに捕まる（満ちていれば捕まらない）。
    if (mist.phaseSeconds >= kMistGrowSeconds * 0.5f && CanCatch(serpent, view, mist.position)) {
        EnterMist(mist, SerpentMistPhase::Pulled);
        mist.pull = 0.0f;
        mist.pullFrom = mist.position;
        Log("MistPulled", tick, mist.position, "kind=ball");
        return;
    }
    // 吸わずに体へ当たる。
    if (view.player != nullptr && Length(Difference(BodyOf(view), mist.position)) <=
                                      std::max(serpent.groundMistHitRadius, 0.1f) + serpent.mistPlayerRadius) {
        const bool hit = Hurt(view, serpent.groundMistDamage, mist.position, PlayerDamageKind::Stagger, 0.0f);
        if (hit) {
            ++ground.mistsHit;
            NoteBlow(serpent, SerpentBlow::Bomb, mist.position, PushFrom(view, plan.from));
            Impact(world, serpent, 0.0f, serpent.feelBombStopFrames);
        }
        EnterMist(mist, SerpentMistPhase::Burst);
        mist.velocity = Scale(mist.velocity, 0.15f);
        LandBomb(world, serpent, view, mist.position, true);
        char extra[64]{};
        std::snprintf(extra, sizeof(extra), "hit=%d direct=1", static_cast<int>(hit));
        Log("MistBurst", tick, mist.position, extra);
        return;
    }
    // 地面で弾ける：そばにいれば当たる。
    if (plan.seconds >= plan.flight) {
        const float miss = view.player != nullptr ? Length(Difference(BodyOf(view), mist.position)) : -1.0f;
        const bool hit = view.player != nullptr && miss <= serpent.groundMistSplashRadius + mist.radius * 0.5f &&
                         Hurt(view, serpent.groundMistDamage, mist.position, PlayerDamageKind::Stagger, 0.0f);
        if (hit) {
            ++ground.mistsHit;
            NoteBlow(serpent, SerpentBlow::Bomb, mist.position, PushFrom(view, mist.position));
            Impact(world, serpent, 0.0f, serpent.feelBombStopFrames);
        } else {
            NoteNear(serpent, view, mist.position, serpent.groundMistTraumaMeters * 0.5f);
        }
        EnterMist(mist, SerpentMistPhase::Burst);
        mist.velocity = {};
        // 地面で弾けた所に火を残し、火球と煙を上げる（場に煙と火が溜まって行く。吸える）。
        LandBomb(world, serpent, view, mist.position, false);
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "hit=%d direct=0 miss=%.2f", static_cast<int>(hit), static_cast<double>(miss));
        Log("MistBurst", tick, mist.position, extra);
    }
}

void StepPulled(Serpent& serpent, SerpentMist& mist, const SerpentPlayerView& view, float dt, uint64_t tick) {
    if (view.gourd == nullptr) {
        EnterMist(mist, SerpentMistPhase::Fade);
        return;
    }
    Gourd& gourd = *view.gourd;
    mist.pull = Clamp01(mist.phaseSeconds / std::max(serpent.mistPullSeconds, kTiny));
    const Vec3 before = mist.position;
    mist.position = Lerp(mist.pullFrom, GourdRules::GetMouthPosition(gourd), VectorMath::Smoothstep(mist.pull));
    mist.velocity = dt > 0.0f ? Scale(Difference(mist.position, before), 1.0f / dt) : Vec3{};
    GourdRules::NotifySwallowing(gourd);
    GourdRules::NotePull(gourd, mist.pull);
    if (mist.pull < 1.0f)
        return;
    Absorb(serpent, mist, view, serpent.groundMistSmoke, tick);
}

void StepMists(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentState& state = serpent.state;
    for (size_t slot = 0; slot < kSerpentMistCapacity; ++slot) {
        SerpentMist& mist = state.mists[slot];
        if (mist.phase == SerpentMistPhase::None)
            continue;
        if (mist.phase == SerpentMistPhase::Absorbed) {
            mist = {};
            serpent.ground.mists[slot] = {};
            continue;
        }
        mist.phaseSeconds += dt;
        switch (mist.phase) {
        case SerpentMistPhase::Fly: StepMistSlot(world, serpent, view, slot, dt, tick); break;
        case SerpentMistPhase::Pulled: StepPulled(serpent, mist, view, dt, tick); break;
        case SerpentMistPhase::Burst:
        case SerpentMistPhase::Fade: {
            mist.position = Add(mist.position, Scale(mist.velocity, dt));
            const float hold =
                mist.phase == SerpentMistPhase::Burst ? serpent.mistBurstSeconds : serpent.mistFadeSeconds;
            if (mist.phaseSeconds >= hold) {
                mist = {};
                serpent.ground.mists[slot] = {};
            }
            break;
        }
        default: break;
        }
    }
}

bool MistsPending(const Serpent& serpent) {
    if (serpent.ground.mistsLeft > 0)
        return true;
    for (size_t slot = 0; slot < kSerpentMistCapacity; ++slot) {
        const SerpentGroundMistKind kind = serpent.ground.mists[slot].kind;
        const SerpentMistPhase phase = serpent.state.mists[slot].phase;
        if ((kind == SerpentGroundMistKind::Held || kind == SerpentGroundMistKind::Arc) &&
            (phase == SerpentMistPhase::Fly || phase == SerpentMistPhase::Pulled))
            return true;
    }
    return false;
}

// ---- 選び方

struct NamedAttack {
    const char* name;
    SerpentGroundAttack attack;
};
constexpr NamedAttack kAttackNames[] = {{"Bolts", SerpentGroundAttack::Bolts},
                                        {"Mists", SerpentGroundAttack::Mists},
                                        {"Bite", SerpentGroundAttack::Bite},
                                        {"DelayedBite", SerpentGroundAttack::Bite},
                                        {"ThunderBite", SerpentGroundAttack::Bite},
                                        {"Breath", SerpentGroundAttack::Breath},
                                        {"Dash", SerpentGroundAttack::Dash},
                                        {"ChaseBolts", SerpentGroundAttack::ChaseBolts},
                                        {"Reverse", SerpentGroundAttack::Reverse}};

// 噛みつきの種類：前半はふつう、後半は遅らせる・雷が混ざる（確かめ用の名前があればそれ）。
SerpentBiteKind ChooseBite(Serpent& serpent) {
    if (serpent.testGroundAttack == "DelayedBite")
        return SerpentBiteKind::Delayed;
    if (serpent.testGroundAttack == "ThunderBite")
        return SerpentBiteKind::Thunder;
    if (!serpent.arena.coiled)
        return SerpentBiteKind::Plain;
    const float pick = Random01(serpent.ground);
    const float delayed = Clamp01(serpent.biteDelayedShare);
    if (pick < delayed)
        return SerpentBiteKind::Delayed;
    if (pick < delayed + Clamp01(serpent.biteThunderShare))
        return SerpentBiteKind::Thunder;
    return SerpentBiteKind::Plain;
}

const char* BiteKindName(SerpentBiteKind kind) {
    switch (kind) {
    case SerpentBiteKind::Delayed: return "Delayed";
    case SerpentBiteKind::Thunder: return "Thunder";
    default: return "Plain";
    }
}

// 技の流れ：外周を回りながら煙火弾を吐き（吸える煙を渡す）、決めた回数を吐き終えたら突き（噛みつきか突進）を出す。
// その繰り返し。同じ突きは 2 回までしか続けない。
SerpentGroundAttack Choose(Serpent& serpent) {
    SerpentGroundRuntime& ground = serpent.ground;
    // 連携：決めてあった続きの技を、間を空けずに出す。
    if (ground.comboNext != SerpentGroundAttack::None) {
        const SerpentGroundAttack next = ground.comboNext;
        ground.comboNext = SerpentGroundAttack::None;
        return next;
    }
    if (!serpent.testGroundAttack.empty()) {
        for (const NamedAttack& entry : kAttackNames)
            if (serpent.testGroundAttack == entry.name)
                return entry.attack;
    }
    // 咆哮と追う雷：突きを groundRoarEvery 回出すたびに、煙火弾の代わりに 1 度出す。
    if (serpent.groundRoarEvery > 0 && ground.cycles >= serpent.groundRoarEvery && ground.bombVolleys == 0)
        return SerpentGroundAttack::ChaseBolts;
    // 煙火弾：玉の枠が空いていなければ、突きへ進む。
    if (ground.bombVolleys < std::max(serpent.groundBombVolleys, 1) && FreeMist(serpent) >= 0)
        return SerpentGroundAttack::Mists;
    SerpentGroundAttack strike = Random01(ground) < Clamp01(serpent.groundBiteShare) ? SerpentGroundAttack::Bite
                                                                                    : SerpentGroundAttack::Dash;
    if (ground.strikeRepeats >= 2 && strike == ground.lastStrike)
        strike = strike == SerpentGroundAttack::Bite ? SerpentGroundAttack::Dash : SerpentGroundAttack::Bite;
    return strike;
}

void Schedule(Serpent& serpent, float delay) {
    SerpentGroundRuntime& ground = serpent.ground;
    const float jitter = std::clamp(serpent.groundIntervalJitter, 0.0f, 0.9f);
    ground.nextSeconds = ground.seconds + std::max(delay, 0.0f) * (1.0f + jitter * (2.0f * Random01(ground) - 1.0f));
}

void Count(uint64_t tick, const SerpentGroundRuntime& ground, const char* attack) {
    GameLog::InfoBounded<400>("Serpent",
                              "GroundCount tick=%llu attack=%s bolts=%d boltsHit=%d mists=%d absorbed=%d mistsHit=%d "
                              "bites=%d biteHits=%d contact=%d smoke=%.1f chase=%d chaseHit=%d runnersHit=%d "
                              "reverses=%d reverseBites=%d stolen=%.1f combos=%d wallHits=%d wallBolts=%d/%d",
                              static_cast<unsigned long long>(tick), attack, ground.boltsFired, ground.boltsHit,
                              ground.mistsThrown, ground.mistsAbsorbed, ground.mistsHit, ground.bites,
                              ground.biteHits, ground.contactHits, static_cast<double>(ground.smokeGiven),
                              ground.chaseFired, ground.chaseHit, ground.runnersHit, ground.reverses,
                              ground.reverseBites, static_cast<double>(ground.smokeStolen), ground.combos,
                              ground.wallHits, ground.wallBoltsHit, ground.wallBolts);
}

// ---- 噛みつきの動き

void HeadTo(Serpent& serpent, Vec3 position, float dt) {
    const Vec3 velocity = dt > 0.0f ? Scale(Difference(position, serpent.state.headPosition), 1.0f / dt) : Vec3{};
    SerpentMotion::SetHead(serpent, position, velocity, dt);
}

// 地面に載った頭の、口先の高さ（地面から m）。
float HeadRest(const Serpent& serpent) { return std::max(serpent.state.bodyRadius, 0.5f) * kHeadRestShare; }

void EnterMove(Serpent& serpent, SerpentArenaMove move, uint64_t tick) {
    serpent.arena.move = move;
    serpent.arena.moveSeconds = 0.0f;
    const Vec3 head = serpent.state.headPosition;
    GameLog::InfoBounded<200>("Serpent", "ArenaMove tick=%llu move=%s head=(%.2f,%.2f,%.2f) speed=%.2f",
                              static_cast<unsigned long long>(tick), SerpentArena::MoveName(move),
                              static_cast<double>(head.x), static_cast<double>(head.y), static_cast<double>(head.z),
                              static_cast<double>(serpent.state.speed));
}

// ---- ブレス

// 島の地面の高さ（プレイヤーの足もと。いなければ伏せる時の地面の高さ）。
float IslandGround(HIKARI::WorldView& world, const Serpent& serpent, const SerpentPlayerView& view) {
    return view.player != nullptr ? Feet(world, view).y : serpent.arenaDownFallbackHeight;
}

Vec3 CenterOf(const Serpent& serpent, float y) { return {serpent.arenaCenterX, y, serpent.arenaCenterZ}; }

// 巻き付いた後に構える所：輪の外へ出るなら、プレイヤーから輪の中心の側へ同じ長さの所に置き直す（輪の外から
// 噛みつく・吸うと、頭が壁を越えて出入りし、吸い込みはプレイヤーを壁へ引き寄せてしまう）。高さは呼ぶ側で決める。
Vec3 KeepInsideCoil(const Serpent& serpent, Vec3 feet, Vec3 post, float reach) {
    if (!serpent.arena.coiled || !serpent.coilWallEnabled)
        return post;
    const Vec3 center{serpent.arenaCenterX, feet.y, serpent.arenaCenterZ};
    const float inside = std::max(serpent.coilRadius - serpent.coilWallPad - kCoilEdgeInside, 1.0f);
    if (Length(Flat(Difference(post, center))) <= inside)
        return post;
    const Vec3 toCenter = Normalize(Flat(Difference(center, feet)), Vec3{1.0f, 0.0f, 0.0f});
    Vec3 placed = Add(feet, Scale(toCenter, reach));
    const Vec3 from = Flat(Difference(placed, center));
    const float out = Length(from);
    if (out > inside)
        placed = Add(center, Scale(from, inside / out));
    placed.y = post.y;
    return placed;
}

// 水平の向き axis を、上から見て degrees 度回した向き。
Vec3 Yawed(Vec3 axis, float degrees) {
    const float angle = degrees * VectorMath::kRadiansPerDegree;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return {axis.x * c - axis.z * s, 0.0f, axis.x * s + axis.z * c};
}

// 向き v を、上から見て degrees 度回した向き（上下の傾きは残す）。
Vec3 Turned(Vec3 v, float degrees) {
    const float angle = degrees * VectorMath::kRadiansPerDegree;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return {v.x * c - v.z * s, v.y, v.x * s + v.z * c};
}

// 水平の単位方向 from を to へ、最大 maxAngle（ラジアン）だけ回す。
Vec3 TurnFlat(Vec3 from, Vec3 to, float maxAngle) {
    const float angle = std::acos(std::clamp(Dot(from, to), -1.0f, 1.0f));
    if (angle <= maxAngle || angle <= kTiny)
        return to;
    return Normalize(VectorMath::TurnToward(from, to, maxAngle / angle), to);
}

// 0〜1 の進み u を、始めに素早く動き出して終わりにゆっくり収まる形にする。over が大きいほど、行き過ぎてから戻る。
float SettleOut(float u, float over) {
    const float v = Clamp01(u) - 1.0f;
    return 1.0f + (over + 1.0f) * v * v * v + over * v * v;
}

// 0〜1 の進み u を、重く動き出してから速まり、行き過ぎて収まる形にする（重い頭を引き抜く動き）。
float HeaveOut(float u, float over) { return SettleOut(VectorMath::Smoothstep(Clamp01(u)), over); }

// 手応えを、見えている頭から遠いほど弱めて出す（reach m より遠ければ出さない）。
void ImpactNear(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float trauma, float reach) {
    if (view.player == nullptr)
        return;
    const float near =
        1.0f - Clamp01(Length(Difference(view.center, SerpentArena::FaceCenter(serpent))) / std::max(reach, 1.0f));
    if (near > 0.0f)
        Impact(world, serpent, trauma * near, 0);
}

// 口から、水平の向き flat へ touch m 先で地面に着く向き（ブレスを吐く向き）。
Vec3 BreathAim(Vec3 mouth, Vec3 flat, float floor, float touch) {
    const float drop = std::max(mouth.y - floor, 0.0f);
    return Normalize(Difference(Scale(flat, std::max(touch, 1.0f)), Vec3{0.0f, drop, 0.0f}), flat);
}

// 吐いた煙を着ける所までの水平の距離：口からプレイヤーまで（近すぎ・遠すぎは収める）。
float BreathTouch(const Serpent& serpent, const SerpentPlayerView& view, Vec3 mouth) {
    const float reach = std::max(serpent.breathRange, 1.0f);
    const float far = std::max(reach - 0.5f * std::max(serpent.breathDepthMeters, 0.0f), kBreathTouchMin);
    if (view.player == nullptr)
        return std::min(0.5f * reach, far);
    return std::clamp(Length(Flat(Difference(view.center, mouth))), kBreathTouchMin, far);
}

MoveResult StepBreath(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt,
                      uint64_t tick, Vec3& travel, bool& watch) {
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const bool hasPlayer = view.player != nullptr;
    const float floor = IslandGround(world, serpent, view);
    const Vec3 center = CenterOf(serpent, floor);
    const float snout = std::max(serpent.arenaSnoutMeters, 0.0f);
    const Vec3 sideways{-ground.breathAxis.z, 0.0f, ground.breathAxis.x};
    switch (arena.move) {
    case SerpentArenaMove::BreathMove: {
        // 止まる所：島の中心から見てプレイヤーの向こう側、プレイヤーから breathStandMeters（島の縁から breathOutside
        // より外へは出ない。プレイヤーが島の中ほどにいれば、島の上まで入って来る）。
        const Vec3 out = Normalize(Flat(Difference(hasPlayer ? view.center : state.headPosition, center)),
                                   Normalize(Flat(Difference(state.headPosition, center)), Vec3{1.0f, 0.0f, 0.0f}));
        // 巻き付いた後は、輪の上（体の壁の上）より外へは出ない。
        const float outside = serpent.arena.coiled ? 0.0f : serpent.breathOutside;
        const float playerOut = hasPlayer ? Length(Flat(Difference(view.center, center))) : EdgeRadius(serpent);
        const float postOut = std::min(playerOut + std::max(serpent.breathStandMeters, 0.0f), EdgeRadius(serpent) + outside);
        ground.breathPost = Add(Add(center, Scale(out, postOut)), Vec3{0.0f, serpent.breathHeight, 0.0f});
        const Vec3 to = Difference(ground.breathPost, state.headPosition);
        const float distance = Length(to);
        if (arena.moveSeconds < 0.5f * dt)
            ground.approachLimit = ApproachLimit(distance, serpent.breathMoveSpeed, serpent.breathMoveSeconds);
        SerpentArena::Steer(serpent, Normalize(to, state.headForward),
                            std::min(serpent.breathMoveSpeed, std::max(distance * 2.0f, 4.0f)), 2.0f, dt);
        watch = hasPlayer;
        if (distance <= 3.0f || arena.moveSeconds >= ground.approachLimit) {
            ground.breathPost = state.headPosition;
            ground.breathAxis = Normalize(Flat(Difference(hasPlayer ? view.center : center, state.headPosition)),
                                          Normalize(Flat(state.headForward), Vec3{0.0f, 0.0f, 1.0f}));
            ground.breathSide = Random01(ground) < 0.5f ? -1.0f : 1.0f;
            ground.breathDirection = Yawed(ground.breathAxis, -0.5f * ground.breathSide * serpent.breathSweepDegrees);
            // 構える：頭のすぐ後ろを首にして、ここからは首の姿勢で動く。見る向きは、いま見ている向きから続ける。
            ground.breathLook = Normalize(FaceForward(state), ground.breathAxis);
            const bool posed = SerpentMotion::BeginNeck(serpent, std::max(serpent.breathNeckMeters, 1.0f));
            char extra[64]{};
            std::snprintf(extra, sizeof(extra), "posed=%d neck=%.1f", static_cast<int>(posed),
                          static_cast<double>(serpent.neck.length));
            Log("BreathRear", tick, state.headPosition, extra);
            EnterMove(serpent, SerpentArenaMove::BreathRear, tick);
        }
        return MoveResult::Continue;
    }
    case SerpentArenaMove::BreathRear: {
        // 首をもたげて後ろへ引き、空を仰いで息を吸う（予備。頭の火が強まる）。引き切ったら、払い始めの向きの地面を
        // 見下ろして止まり、小さく震えてから吐く。
        const float rearSeconds = std::max(serpent.breathRearSeconds, 0.05f);
        const float hold = std::max(serpent.breathHoldSeconds, 0.0f);
        const float t = arena.moveSeconds;
        const float rear = SettleOut(t / rearSeconds, kBreathRearOver);
        const float left = rearSeconds + hold - t;
        const float tremble = left < kTrembleSeconds ? 1.0f - std::max(left, 0.0f) / kTrembleSeconds : 0.0f;
        const Vec3 at = Add(Add(ground.breathPost,
                                Add(Scale(ground.breathAxis, -std::max(serpent.breathRearBack, 0.0f) * rear),
                                    Vec3{0.0f, serpent.breathRearMeters * rear, 0.0f})),
                            Scale(sideways, kTrembleMeters * tremble * std::sin(VectorMath::kTau * kTrembleRate * t)));
        const Vec3 startFlat = Yawed(ground.breathAxis, -0.5f * ground.breathSide * serpent.breathSweepDegrees);
        const Vec3 skyward = Normalize(Add(ground.breathAxis, Vec3{0.0f, kBreathSkyTilt, 0.0f}), ground.breathAxis);
        // 吐く所：いまプレイヤーがいる距離（吐き始めに決まる）。吐く間は頭を前へ突き出すので、その時の口先から測る。
        const Vec3 sweepMouth =
            Add(ground.breathPost, Scale(ground.breathAxis, std::max(serpent.breathThrustMeters, 0.0f) + snout));
        ground.breathTouch = BreathTouch(serpent, view, sweepMouth);
        const Vec3 startMouth = Add(at, Scale(startFlat, snout));
        const Vec3 down = BreathAim(startMouth, startFlat, floor, ground.breathTouch);
        const float sky = VectorMath::Smoothstep(Clamp01(t / (kBreathSkyShare * rearSeconds)));
        const float aim = VectorMath::Smoothstep(Clamp01(
            (t - kBreathAimFrom * rearSeconds) / std::max((1.0f - kBreathAimFrom) * rearSeconds + 0.5f * hold, 0.05f)));
        const Vec3 look = Normalize(Lerp(Lerp(ground.breathLook, skyward, sky), down, aim), down);
        const float shape = Clamp01(rear);
        SerpentMotion::PoseHead(serpent, at, look, kBreathNeckLift * shape, kBreathNeckSide * ground.breathSide * shape,
                                dt);
        travel = look;
        ground.breathDirection = down;
        if (t + kTiny < rearSeconds + hold)
            return MoveResult::Continue;
        ground.breathHitClock = 0.0f;
        ground.breathPuffClock = 0.0f;
        Log("BreathBegin", tick, state.headPosition, "");
        GameSound::PlayAt(Se::BossBreathDarkSmoke, {state.headPosition.x, state.headPosition.y, state.headPosition.z});
        EnterMove(serpent, SerpentArenaMove::BreathSweep, tick);
        return MoveResult::Continue;
    }
    case SerpentArenaMove::BreathSweep: {
        // 吐く：溜めた首を伸ばして頭を前へ突き出して下げ、払う向きへ頭ごと振る。
        const float length = std::max(serpent.breathSeconds, 0.1f);
        const float t = arena.moveSeconds;
        const float progress = Clamp01(t / length);
        const float snap = SettleOut(t / kBreathSnapSeconds, kBreathSnapOver);
        const float swing = (progress - 0.5f) * ground.breathSide;
        const Vec3 flat = Yawed(ground.breathAxis, swing * serpent.breathSweepDegrees);
        const float back =
            Lerp(std::max(serpent.breathRearBack, 0.0f), -std::max(serpent.breathThrustMeters, 0.0f), snap);
        const float rise = Lerp(serpent.breathRearMeters, -std::max(serpent.breathDropMeters, 0.0f), snap);
        const Vec3 at = Add(ground.breathPost,
                            Add(Add(Scale(ground.breathAxis, -back),
                                    Scale(sideways, 2.0f * swing * std::max(serpent.breathSwingMeters, 0.0f))),
                                Vec3{0.0f, rise, 0.0f}));
        // 地面を払う向き（吐き始めにプレイヤーがいた距離で地面に着く）。
        ground.breathDirection = BreathAim(Add(at, Scale(flat, snout)), flat, floor, ground.breathTouch);
        SerpentMotion::PoseHead(serpent, at, ground.breathDirection, kBreathNeckLift * (1.0f - 0.5f * Clamp01(snap)),
                                0.0f, dt);
        travel = ground.breathDirection;
        const Vec3 mouth =
            Add(at, Scale(ground.breathDirection, snout + std::max(serpent.groundMistMouth, 0.0f)));
        const float reach = std::max(serpent.breathRange, 1.0f);
        // 見た目へ渡す：吐いている強さ（始めにすぐ上がる）と、口先・吐く向き・届く長さ。
        state.breath = std::min(1.0f, state.breath + dt / kBreathOnSeconds);
        state.breathMouth = Add(at, Scale(ground.breathDirection, snout));
        state.breathAxis = ground.breathDirection;
        // 口先から地面に着く所までの長さ（吐く向きに沿って）と、その先を這う分まで足した長さ。
        state.breathTouch = std::hypot(ground.breathTouch, std::max(state.breathMouth.y - floor, 0.0f));
        state.breathReach = state.breathTouch + std::max(serpent.breathDepthMeters, 0.0f);
        // 地面に着く所（その所の地面の高さ）。
        const Vec3 land = Add(state.breathMouth, Scale(ground.breathDirection, state.breathTouch));
        state.breathLand = {land.x, GroundAt(world, view, land.x, land.z, floor, floor), land.z};
        if (hasPlayer) {
            const Vec3 to = Flat(Difference(view.center, mouth));
            const float distance = Length(to);
            const float cosine = distance > kTiny ? Dot(to, flat) / distance : 1.0f;
            // 当たるのは、煙が地面に着く所の手前と奥（breathDepthMeters）。頭の真下へ走り込めば当たらない。
            const bool inside = distance <= reach &&
                                std::fabs(distance - ground.breathTouch) <= std::max(serpent.breathDepthMeters, 0.0f) &&
                                cosine >= std::cos(serpent.breathHalfAngle * VectorMath::kRadiansPerDegree);
            if (inside) {
                const Vec3 facing = Add(view.center, Scale(Normalize(to, flat), -4.0f));
                const bool catching = ground.breathTaken < serpent.breathSmokeMax && CanCatch(serpent, view, facing);
                if (catching) {
                    Gourd& gourd = *view.gourd;
                    const float want = std::min(serpent.breathSmokePerSecond * dt, serpent.breathSmokeMax - ground.breathTaken);
                    const float added = GourdRules::AddSmoke(gourd, want);
                    ground.breathTaken += std::max(want, 0.0f);
                    ground.smokeGiven += added;
                    GourdRules::NotifySwallowing(gourd);
                    ground.breathHitClock -= dt;
                    if (ground.breathHitClock <= 0.0f) {
                        ground.breathHitClock += std::max(serpent.breathHitSeconds, 0.05f);
                        GourdRules::NotifyCatch(gourd, 1, false, true);
                        char extra[96]{};
                        std::snprintf(extra, sizeof(extra), "taken=%.2f smoke=%.2f", static_cast<double>(ground.breathTaken),
                                      static_cast<double>(GourdRules::GetSmoke(gourd)));
                        Log("BreathCatch", tick, view.center, extra);
                    }
                } else {
                    ground.breathHitClock -= dt;
                    if (ground.breathHitClock <= 0.0f) {
                        ground.breathHitClock += std::max(serpent.breathHitSeconds, 0.05f);
                        const bool hit = Hurt(view, serpent.breathDamage, mouth, PlayerDamageKind::Stagger, 0.0f);
                        if (hit) {
                            ++ground.breathHits;
                            NoteBlow(serpent, SerpentBlow::Breath, mouth, flat);
                        }
                        char extra[64]{};
                        std::snprintf(extra, sizeof(extra), "hit=%d distance=%.1f", static_cast<int>(hit),
                                      static_cast<double>(distance));
                        Log("BreathHit", tick, view.center, extra);
                    }
                }
            }
        }
        if (t + kTiny < length)
            return MoveResult::Continue;
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "taken=%.2f hits=%d", static_cast<double>(ground.breathTaken), ground.breathHits);
        Log("BreathEnd", tick, state.headPosition, extra);
        // 伏せる所：見えている頭の真ん中が、止まっていた所から前（吐いていた側）へ breathSagAhead 出た地面の上
        // （島の縁・輪から breathSagInside より内に収める）。頭は吐いていた側を向き、口先を少し下げる。
        Vec3 face = Add(ground.breathPost, Scale(ground.breathAxis, std::max(serpent.breathSagAhead, 0.0f)));
        const Vec3 fromCenter = Flat(Difference(face, center));
        const float faceOut = Length(fromCenter);
        const float limit = std::max(EdgeRadius(serpent) - std::max(serpent.breathSagInside, 0.0f), 1.0f);
        if (faceOut > limit)
            face = Add(center, Scale(fromCenter, limit / faceOut));
        face.y = GroundAt(world, view, face.x, face.z, floor, floor) + std::max(serpent.breathSagHeight, 0.0f);
        ground.breathLook =
            Normalize(Add(ground.breathAxis, Vec3{0.0f, -kBreathSagTilt, 0.0f}), ground.breathAxis);
        ground.breathSag = Difference(face, Scale(ground.breathLook, std::max(serpent.arenaFaceMeters, 0.0f)));
        ground.breathFrom = state.headPosition;
        ground.breathLanded = false;
        EnterMove(serpent, SerpentArenaMove::BreathRecover, tick);
        return MoveResult::Continue;
    }
    case SerpentArenaMove::BreathRecover: {
        // 吐き切って、頭が島の縁の内へ落ちて伏せる（隙。そばにいれば撃てる）。重さで速まりながら落ち、落ちた所で
        // 地面が揺れる。伏せている間は、息づかいで小さく上下する。終わりに頭を起こして、外周へ戻る。
        const float total = std::max(serpent.breathRecoverSeconds, kBreathFallSeconds + kBreathRiseSeconds);
        const float t = arena.moveSeconds;
        const float fall = Clamp01(t / kBreathFallSeconds);
        const float drop = fall * fall;
        if (!ground.breathLanded && fall >= 1.0f) {
            ground.breathLanded = true;
            const Vec3 chin = Add(ground.breathSag, Scale(ground.breathLook, snout));
            ++state.slamSerial;
            state.slamScale = 1.0f;
            state.slamAt = {chin.x, GroundAt(world, view, chin.x, chin.z, floor, floor), chin.z};
            ImpactNear(world, serpent, view, kBreathLandTrauma, serpent.feelBiteImpactMeters);
            SerpentSway::Ripple(serpent, ground.breathLook, kBreathLandRipple);
            Log("BreathSag", tick, state.headPosition, "");
        }
        const float lift = VectorMath::Smoothstep(Clamp01((t - (total - kBreathRiseSeconds)) / kBreathRiseSeconds));
        const float bob = ground.breathLanded
                              ? kBreathBobMeters * std::sin(VectorMath::kTau * kBreathBobRate * (t - kBreathFallSeconds))
                              : 0.0f;
        const Vec3 at = Add(Lerp(ground.breathFrom, ground.breathSag, drop),
                            Vec3{0.0f, kBreathRiseMeters * lift + bob, 0.0f});
        const Vec3 look = Normalize(Lerp(ground.breathDirection, ground.breathLook, VectorMath::Smoothstep(fall)),
                                    ground.breathLook);
        SerpentMotion::PoseHead(serpent, at, look, Lerp(0.5f * kBreathNeckLift, kBreathSagNeckLift, drop), 0.0f, dt);
        travel = look;
        if (t + kTiny < total)
            return MoveResult::Continue;
        if (arena.downPending)
            return MoveResult::DownHere;
        SerpentMotion::EndNeck(serpent);
        return MoveResult::Done;
    }
    default: return MoveResult::Done;
    }
}

// ---- 突進（地面には潜らない。外周を回る空で溜め、地面すれすれを一直線に突き抜ける）

MoveResult StepDash(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick,
                    Vec3& travel, bool& watch) {
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const bool hasPlayer = view.player != nullptr;
    const float floor = IslandGround(world, serpent, view);
    const Vec3 center = CenterOf(serpent, floor);
    watch = false;
    switch (arena.move) {
    case SerpentArenaMove::DashCoil: {
        // 溜め：いる所で首をもたげて頭を引き、プレイヤーを見据える（向きは追い続ける）。引き切ったら見据えたまま
        // 止まり、終わりに小さく震えてから飛び出す。溜めの間、そばでは地面が低く震え、だんだん強くなる。
        if (arena.moveSeconds < 0.5f * dt) {
            const Vec3 ahead = Normalize(Flat(state.headForward), Vec3{0.0f, 0.0f, 1.0f});
            ground.dashFrom = state.headPosition;
            ground.dashDirection =
                hasPlayer ? Normalize(Flat(Difference(view.center, state.headPosition)), ahead) : ahead;
            ground.biteSide = Random01(ground) < 0.5f ? -1.0f : 1.0f;
            ground.rumbleClock = 0.0f;
            const bool posed = SerpentMotion::BeginNeck(serpent, std::max(serpent.dashNeckMeters, 1.0f));
            char extra[64]{};
            std::snprintf(extra, sizeof(extra), "posed=%d neck=%.1f", static_cast<int>(posed),
                          static_cast<double>(serpent.neck.length));
            Log("DashCoil", tick, state.headPosition, extra);
        }
        const float coil = std::max(serpent.dashCoilSeconds, 0.05f);
        const float t = arena.moveSeconds;
        if (hasPlayer) {
            const Vec3 desired = Normalize(Flat(Difference(view.center, ground.dashFrom)), ground.dashDirection);
            ground.dashDirection =
                TurnFlat(ground.dashDirection, desired,
                         std::max(serpent.groundBiteTrackDegrees, 0.0f) * VectorMath::kRadiansPerDegree * dt);
        }
        const float rear = SettleOut(t / (coil * kDashRearShare), kRearOvershoot);
        const float left = coil - t;
        const float tremble = left < kTrembleSeconds ? 1.0f - std::max(left, 0.0f) / kTrembleSeconds : 0.0f;
        const Vec3 side{-ground.dashDirection.z, 0.0f, ground.dashDirection.x};
        const Vec3 at =
            Add(Add(ground.dashFrom, Add(Scale(ground.dashDirection, -std::max(serpent.dashCoilBack, 0.0f) * rear),
                                         Vec3{0.0f, std::max(serpent.dashCoilRise, 0.0f) * rear, 0.0f})),
                Scale(side, kTrembleMeters * tremble * std::sin(VectorMath::kTau * kTrembleRate * t)));
        const Vec3 look = hasPlayer ? Normalize(Difference(BodyOf(view), at), ground.dashDirection) : ground.dashDirection;
        const float shape = Clamp01(rear);
        SerpentMotion::PoseHead(serpent, at, look, std::max(serpent.groundBiteNeckLift, 0.0f) * shape,
                                std::max(serpent.groundBiteNeckSide, 0.0f) * ground.biteSide * shape, dt);
        travel = look;
        ground.rumbleClock -= dt;
        if (ground.rumbleClock <= 0.0f) {
            ground.rumbleClock += 0.2f;
            ImpactNear(world, serpent, view, serpent.dashCoilTrauma * Lerp(0.4f, 1.0f, Clamp01(t / coil)),
                       2.0f * serpent.feelBiteImpactMeters);
        }
        if (t + kTiny < coil)
            return MoveResult::Continue;
        // 飛び出す：いまプレイヤーがいる所へ向けて。
        const Vec3 aim = hasPlayer ? view.center : center;
        ground.dashDirection = Normalize(Flat(Difference(aim, state.headPosition)), ground.dashDirection);
        ground.dashAim = aim;
        ground.dashOut = false;
        ground.dashLocked = !hasPlayer;
        ground.dashPassed = false;
        ground.dashTrail = std::max(serpent.dashTrailMeters, 0.0f);
        ground.dashBurning = false;
        ground.dashNow = 0.0f;
        ImpactNear(world, serpent, view, kDashLaunchTrauma, 2.0f * serpent.feelBiteImpactMeters);
        GameSound::PlayAt(Se::BossDash, SoundAt(state.headPosition));
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "direction=(%.2f,%.2f) run=%.1f", static_cast<double>(ground.dashDirection.x),
                      static_cast<double>(ground.dashDirection.z),
                      static_cast<double>(Length(Flat(Difference(aim, state.headPosition)))));
        Log("DashCross", tick, state.headPosition, extra);
        EnterMove(serpent, SerpentArenaMove::DashCross, tick);
        return MoveResult::Continue;
    }
    case SerpentArenaMove::DashCross: {
        // 溜めから一気に速さを上げ、地面すれすれへ降りながらプレイヤーへ突っ込み、通り過ぎた後も地面すれすれを進んで
        // から、外周を回る高さへ上がる（地面には潜らない。姿を見せたまま外周へ戻る）。
        ground.dashNow = std::min(ground.dashNow + std::max(serpent.dashAcceleration, 1.0f) * dt,
                                  std::max(serpent.dashSpeed, 1.0f));
        // 向き：プレイヤーまで dashLockMeters を切るまでは、少しずつ追う（早くよけても追われる）。切ったら変えない。
        if (hasPlayer && !ground.dashLocked) {
            const Vec3 to = Flat(Difference(view.center, state.headPosition));
            ground.dashAim = view.center;
            if (Length(to) <= std::max(serpent.dashLockMeters, 0.0f) || Dot(to, ground.dashDirection) <= 0.0f)
                ground.dashLocked = true;
            else
                ground.dashDirection =
                    TurnFlat(ground.dashDirection, Normalize(to, ground.dashDirection),
                             std::max(serpent.dashTrackDegrees, 0.0f) * VectorMath::kRadiansPerDegree * dt);
        }
        Vec3 at = Add(state.headPosition, Scale(ground.dashDirection, ground.dashNow * dt));
        // 通り過ぎた長さ（向きを決め切った時にプレイヤーがいた所から先へ）。決めた長さを過ぎるか、外周の輪まで来たら上がる。
        const float beyond = Dot(Flat(Difference(at, ground.dashAim)), ground.dashDirection);
        const float flat = Length(Flat(Difference(at, center)));
        const float ring = serpent.arena.coiled ? serpent.coilRadius : serpent.arenaRadius;
        ground.dashOut = ground.dashOut || beyond >= std::max(serpent.dashPassMeters, 0.0f) ||
                         (beyond > 0.0f && flat >= ring);
        const float below = GroundAt(world, view, at.x, at.z, at.y, floor);
        const float skim = below + std::max(serpent.dashHeight, 0.0f);
        const float cruise = serpent.arena.coiled ? below + serpent.coilCircleHeight : serpent.arenaHeight;
        at.y = VectorMath::Approach(at.y, ground.dashOut ? cruise : skim,
                                    ground.dashOut ? kDashExitSeconds : kDashDropSeconds, dt);
        // 地面すれすれより下へは行かない（上り坂でも、腹が地面に潜らない）。
        at.y = std::max(at.y, skim);
        HeadTo(serpent, at, dt);
        travel = ground.dashDirection;
        // 地を削る：地面すれすれを進む間、決めた長さごとに、口先の下から土くれと煙を上げ、そばなら揺らす。
        if (!ground.dashOut && at.y <= skim + kDashLowBand && serpent.dashTrailMeters > 0.0f) {
            ground.dashTrail += ground.dashNow * dt;
            if (ground.dashTrail >= serpent.dashTrailMeters) {
                ground.dashTrail = 0.0f;
                const Vec3 snout = SerpentArena::Snout(serpent);
                ++state.slamSerial;
                state.slamScale = 1.0f;
                state.slamAt = {snout.x, GroundAt(world, view, snout.x, snout.z, at.y, floor), snout.z};
                state.slamScale = kDashSlamScale;
                ImpactNear(world, serpent, view, serpent.dashTrailTrauma, serpent.feelBiteImpactMeters);
                // 削った跡に火を残し（前の所からここまで）、火球を上げる。
                if (serpent.dashBurnWidth > 0.0f) {
                    if (ground.dashBurning) {
                        BurnFieldAccess::PaintSegment(world, ground.dashBurnFrom, state.slamAt, serpent.dashBurnWidth,
                                                      serpent.dashBurnSeconds);
                        // 火がすぐ立つように、塗った跡の真ん中へ燃料を撒く。
                        BurnFieldAccess::AddBlast(
                            world, Add(Lerp(ground.dashBurnFrom, state.slamAt, 0.5f), Vec3{0.0f, kFireBlastLift, 0.0f}),
                            std::max(serpent.dashBurnWidth * 0.6f, 0.6f), BurnBlastKind::Kindle);
                    }
                    ground.dashBurnFrom = state.slamAt;
                    ground.dashBurning = true;
                }
                BurnFieldAccess::AddBlast(world, Add(state.slamAt, Vec3{0.0f, kFireBlastLift, 0.0f}),
                                          serpent.groundFireBlastRadius * kDashBlastShare, BurnBlastKind::Hit);
            }
        }
        if (hasPlayer && !ground.dashHit && !ground.dashOut && HeadTouches(serpent, view, serpent.dashHitRadius)) {
            // 突き進む道の外へ、斜め前に吹き飛ばす（まっすぐ前へ飛ばすと、後から来る体に続けて当たる）。
            const Vec3 across{-ground.dashDirection.z, 0.0f, ground.dashDirection.x};
            const float lateral = Dot(Flat(Difference(view.center, state.headPosition)), across);
            const Vec3 push = Normalize(Add(Scale(across, lateral >= 0.0f ? 1.0f : -1.0f), Scale(ground.dashDirection, 0.6f)),
                                        ground.dashDirection);
            ground.dashHit = Hurt(view, serpent.dashDamage, Difference(view.center, Scale(push, 3.0f)),
                                  PlayerDamageKind::Knockback, serpent.dashKnockback);
            if (ground.dashHit) {
                ++ground.dashHits;
                ground.contactGuard = std::max(serpent.groundContactGuardSeconds, 0.0f);
                PlayerRules::ShapeKnockback(*view.player, kDashBlow);
                NoteBlow(serpent, SerpentBlow::Dash, SerpentArena::FaceCenter(serpent), push);
                Impact(world, serpent, serpent.feelBittenTrauma, serpent.feelDashStopFrames);
                GameSound::PlayAt(Se::BossHeavyBodyfall, SoundAt(state.headPosition));
                Log("DashHit", tick, state.headPosition, "");
            }
        }
        // そばを通り過ぎた時：当たらなくても強く揺らす（重さ）。
        if (hasPlayer && !ground.dashPassed &&
            Dot(Flat(Difference(view.center, SerpentArena::FaceCenter(serpent))), ground.dashDirection) <= 0.0f) {
            ground.dashPassed = true;
            if (!ground.dashHit) {
                ImpactNear(world, serpent, view, serpent.feelBiteImpactTrauma, serpent.feelBiteImpactMeters);
                NoteNear(serpent, view, SerpentArena::FaceCenter(serpent), serpent.feelBiteImpactMeters);
            }
        }
        // 長い体がそばを通っている間、地鳴りが続く（いちばん近い体の節との距離で強まる）。
        if (hasPlayer && ground.dashPassed) {
            float nearest = kDashTremorMeters;
            for (size_t index = 0; index < state.spineCount; ++index)
                nearest = std::min(nearest, Length(Difference(view.center, state.spine[index].position)));
            ground.tremor = std::max(ground.tremor, 1.0f - Clamp01(nearest / kDashTremorMeters));
        }
        const bool done = (ground.dashOut && at.y >= cruise - 2.0f) || arena.moveSeconds >= serpent.dashSeconds;
        return done ? MoveResult::Done : MoveResult::Continue;
    }
    default: return MoveResult::Done;
    }
}

// ---- 雷の噛みつき：刺さった所から地を走る雷

void StartRunners(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, Vec3 at, Vec3 lunge,
                  uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    // 1 本目はプレイヤーへ（いなければ飛びかかった向き）、残りは 90 度ずつ。
    const Vec3 along = Normalize(Flat(lunge), Vec3{1.0f, 0.0f, 0.0f});
    const Vec3 first = view.player != nullptr ? Normalize(Flat(Difference(view.center, at)), along) : along;
    const float floor = GroundAt(world, view, at.x, at.z, at.y, at.y);
    int active = 0;
    for (size_t index = 0; index < kSerpentGroundRunnerCapacity; ++index) {
        SerpentGroundRunner runner{};
        runner.active = true;
        runner.direction = Yawed(first, 90.0f * static_cast<float>(index));
        runner.front = {at.x, floor, at.z};
        runner.lastMark = Add(runner.front, Vec3{0.0f, kRunnerLift, 0.0f});
        ground.runners[index] = runner;
    }
    for (const SerpentGroundRunner& runner : ground.runners)
        active += runner.active ? 1 : 0;
    char extra[80]{};
    std::snprintf(extra, sizeof(extra), "first=(%.2f,%.2f) active=%d", static_cast<double>(first.x),
                  static_cast<double>(first.z), active);
    Log("Runners", tick, at, extra);
}

void StepRunners(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    const Vec3 center = CenterOf(serpent, 0.0f);
    for (SerpentGroundRunner& runner : ground.runners) {
        if (!runner.active)
            continue;
        const Vec3 from = runner.front;
        Vec3 next = Add(from, Scale(runner.direction, std::max(serpent.runnerSpeed, 0.1f) * dt));
        next.y = GroundAt(world, view, next.x, next.z, from.y, from.y);
        runner.front = next;
        runner.travelled += Length(Flat(Difference(next, from)));
        // 火花：先端の少し上で、前の火花からつなぐ（雲の雷と同じ見た目。閃光・揺れは出さない）。
        runner.markClock -= dt;
        if (runner.markClock <= 0.0f) {
            runner.markClock += std::max(serpent.runnerMarkSeconds, 0.02f);
            const Vec3 side{-runner.direction.z, 0.0f, runner.direction.x};
            const Vec3 mark = Add(Add(next, Vec3{0.0f, kRunnerLift, 0.0f}),
                                  Scale(side, RandomRange(ground, -kRunnerJitter, kRunnerJitter)));
            if (SerpentAttacks::AddShowBolt(serpent, runner.lastMark, mark, 0.0f, 0.02f, tick))
                SerpentAttacks::MarkQuiet(serpent, serpent.attack.serial);
            runner.lastMark = mark;
        }
        // 当たり：先端が通った線から水平に半径の中（高さの幅の中）。
        if (!runner.hit && view.player != nullptr) {
            const Vec3 body = view.center;
            const Vec3 segment = Flat(Difference(next, from));
            const float length2 = Dot(segment, segment);
            const float s = length2 > kTiny ? Clamp01(Dot(Flat(Difference(body, from)), segment) / length2) : 1.0f;
            const Vec3 closest = Add(from, Scale(Difference(next, from), s));
            const float miss = Length(Flat(Difference(body, closest)));
            if (miss <= serpent.runnerHitRadius && std::fabs(body.y - closest.y) <= kRunnerHitHeight) {
                runner.hit = Hurt(view, serpent.runnerDamage, closest, PlayerDamageKind::Stagger, 0.0f);
                if (runner.hit) {
                    ++ground.runnersHit;
                    NoteBlow(serpent, SerpentBlow::Bolt, BodyOf(view), Vec3{0.0f, -1.0f, 0.0f});
                    Impact(world, serpent, 0.0f, serpent.feelBoltStopFrames);
                    Log("RunnerHit", tick, closest, "");
                }
            }
        }
        const bool beyond = Length(Flat(Difference(next, center))) > EdgeRadius(serpent);
        if (runner.travelled >= serpent.runnerLength || beyond)
            runner.active = false;
    }
}

// ---- 追う雷

void StartChase(Serpent& serpent, const SerpentPlayerView& view, uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    const float call = std::max(serpent.chaseCallSeconds, 0.05f);
    const int count = std::clamp(serpent.chaseCount, 1, 8);
    const float gap = std::max(serpent.chaseGapSeconds, 0.05f);
    // 1 本ずつ組んでから枠へ写す（枠の中で値を 1 つずつ書く形は、最適化で 2 本目からの有効の印が消えた）。
    SerpentGroundStrike planned{};
    planned.active = true;
    planned.source = SerpentStrikeSource::Chase;
    planned.target = view.center;
    planned.origin = Add(view.center, Vec3{0.0f, std::max(serpent.groundBoltHeight, 1.0f), 0.0f});
    planned.strikeIn = std::max(serpent.chaseLeaderSeconds, 0.02f);
    int made = 0;
    while (made < count) {
        const int slot = FreeStrike(ground);
        if (slot < 0)
            break;
        planned.delay = call + static_cast<float>(made) * gap;
        ground.strikes[slot] = planned;
        ++made;
    }
    ground.cloudLeft = call;
    ground.cloudClock = 0.0f;
    ground.cloudAt = Add(view.center, Vec3{0.0f, std::max(serpent.groundBoltHeight, 1.0f), 0.0f});
    char extra[64]{};
    std::snprintf(extra, sizeof(extra), "count=%d call=%.2f", made, static_cast<double>(call));
    Log("ChaseCall", tick, view.center, extra);
}

// ---- 咆哮と追う雷：プレイヤーへ向き直って吠え（画面が頭から外へ流れる）、そのあと足もとへ雷を続けて落とす

MoveResult StepRoar(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick,
                    Vec3& travel, bool& watch) {
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const bool hasPlayer = view.player != nullptr;
    watch = false;
    // 寄る：プレイヤーの正面（いまいる側）の、決めた距離と高さの所へ飛んで行く（遠くで吠えても伝わらない）。着いたら、
    // 頭のすぐ後ろを首にして、ここからは首の姿勢で動く。
    if (!ground.roarArrived) {
        const float stand = std::max(serpent.roarStandMeters, 0.0f);
        if (hasPlayer && stand > 0.0f) {
            const Vec3 feet = Feet(world, view);
            const Vec3 toHead = Normalize(Flat(Difference(state.headPosition, feet)), Vec3{1.0f, 0.0f, 0.0f});
            Vec3 post = Add(feet, Scale(toHead, stand));
            post.y = feet.y + std::max(serpent.roarStandHeight, 0.0f);
            const Vec3 to = Difference(post, state.headPosition);
            const float distance = Length(to);
            if (arena.moveSeconds < 0.5f * dt)
                ground.approachLimit =
                    ApproachLimit(distance, serpent.groundBiteApproachSpeed, serpent.groundBiteApproachSeconds);
            if (distance > 4.0f && arena.moveSeconds < ground.approachLimit) {
                const float speed = std::min(serpent.groundBiteApproachSpeed, std::max(distance * 2.0f, 4.0f));
                SerpentArena::Steer(serpent, Normalize(to, state.headForward), speed, 2.0f, dt);
                travel = state.headForward;
                watch = true;
                return MoveResult::Continue;
            }
        }
        ground.roarArrived = true;
        ground.roarStart = arena.moveSeconds;
        const Vec3 ahead = Normalize(Flat(state.headForward), Vec3{0.0f, 0.0f, 1.0f});
        ground.roarFrom = state.headPosition;
        ground.roarFacing = hasPlayer ? Normalize(Flat(Difference(view.center, state.headPosition)), ahead) : ahead;
        ground.biteSide = Random01(ground) < 0.5f ? -1.0f : 1.0f;
        ground.roared = false;
        (void)SerpentMotion::BeginNeck(serpent, std::max(serpent.dashNeckMeters, 1.0f));
    }
    const float face = std::max(serpent.roarFaceSeconds, 0.05f);
    const float hold = std::max(serpent.roarHoldSeconds, 0.1f);
    const float t = arena.moveSeconds - ground.roarStart;
    if (hasPlayer) {
        const Vec3 desired = Normalize(Flat(Difference(view.center, ground.roarFrom)), ground.roarFacing);
        ground.roarFacing =
            TurnFlat(ground.roarFacing, desired,
                     std::max(serpent.groundBiteTrackDegrees, 0.0f) * 2.0f * VectorMath::kRadiansPerDegree * dt);
    }
    // 向き直りながら首をもたげて頭を引き、吠える瞬間に頭を突き出す（行き過ぎて収まる）。吠えている間は、頭が小さく
    // 震え続ける。
    const float rear = SettleOut(t / face, kRearOvershoot);
    const float roaring = t - face;
    const float thrust = roaring > 0.0f ? SettleOut(roaring / kRoarThrustSeconds, kRoarThrustOver) : 0.0f;
    const float shake = roaring > 0.0f ? 1.0f - Clamp01(roaring / hold) : 0.0f;
    const Vec3 side{-ground.roarFacing.z, 0.0f, ground.roarFacing.x};
    const float along = std::max(serpent.roarThrust, 0.0f) * thrust - std::max(serpent.roarBack, 0.0f) * rear;
    const Vec3 at = Add(Add(ground.roarFrom, Add(Scale(ground.roarFacing, along),
                                                 Vec3{0.0f, std::max(serpent.roarRise, 0.0f) * rear, 0.0f})),
                        Scale(side, kRoarShakeMeters * shake * std::sin(VectorMath::kTau * kRoarShakeRate * t)));
    const Vec3 look = hasPlayer ? Normalize(Difference(BodyOf(view), at), ground.roarFacing) : ground.roarFacing;
    const float shape = Clamp01(rear);
    SerpentMotion::PoseHead(serpent, at, look, std::max(serpent.groundBiteNeckLift, 0.0f) * shape,
                            std::max(serpent.groundBiteNeckSide, 0.0f) * ground.biteSide * shape, dt);
    travel = look;
    // 吠えている間、声の圧で画が震え続ける（近いほど強い。終わりへ向けて弱まる）。
    if (roaring >= 0.0f && hasPlayer)
        ground.tremor = std::max(ground.tremor,
                                 std::sqrt(shake) * (1.0f - Clamp01(HeadDistance(serpent, view) / kRoarTremorMeters)));
    if (!ground.roared && roaring >= 0.0f) {
        ground.roared = true;
        state.roarSeconds = 0.0f;
        Impact(world, serpent, serpent.roarTrauma, 0);
        GameSound::PlayAt(Se::BossRoar, SoundAt(state.headPosition));
        Log("Roar", tick, state.headPosition, "");
    }
    if (t + kTiny < face + hold)
        return MoveResult::Continue;
    // 吠え終えた：足もとへ追う雷を落とし始める。次の技は、雷が落ち切ってから。
    if (hasPlayer) {
        StartChase(serpent, view, tick);
        ground.extraDelay = std::max(serpent.chaseCallSeconds, 0.0f) +
                            static_cast<float>(std::clamp(serpent.chaseCount, 1, 8)) *
                                std::max(serpent.chaseGapSeconds, 0.05f);
    }
    SerpentMotion::EndNeck(serpent);
    return MoveResult::Done;
}

// ---- 巻き付いた輪の壁（押し返し・触れた当たり・壁から内へ落ちる雷）

void StepWall(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    const SerpentArenaRuntime& arena = serpent.arena;
    ground.wallGuard = std::max(0.0f, ground.wallGuard - dt);
    if (!serpent.coilWallEnabled || !arena.coiled || view.player == nullptr || arena.move == SerpentArenaMove::Flee)
        return;
    const Vec3 center = CenterOf(serpent, view.center.y);
    const Vec3 out = Flat(Difference(view.center, center));
    const float flat = Length(out);
    const float limit = serpent.coilRadius - serpent.coilWallPad;
    if (flat > limit && flat > kTiny) {
        const Vec3 inward = Scale(out, -1.0f / flat);
        // 押し返す（転がりの無敵でも抜けられない）。食らいの吹き飛びの間は、その動きに任せる。
        if (view.player->recoilFramesLeft == 0)
            PlayerRules::AddRecoil(*view.player, inward, std::min(flat - limit + 0.3f, kWallPushPerFrame), 1);
        // 叩きつけの気流で押し込まれている間（巻き付きの途中）は、壁に触れても当てない。
        if (ground.wallGuard <= 0.0f && arena.wallRise > 0.5f && !SerpentArena::Coiling(arena.move)) {
            const Vec3 from = Add(center, Scale(out, (serpent.coilRadius + 2.0f) / flat));
            const bool hit = Hurt(view, serpent.coilWallDamage, from, PlayerDamageKind::Knockback,
                                  serpent.coilWallKnockback);
            if (hit) {
                NoteBlow(serpent, SerpentBlow::Body, from, inward);
                ground.wallGuard = std::max(serpent.coilWallGuardSeconds, 0.0f);
                ground.contactGuard = std::max(ground.contactGuard, ground.wallGuard);
                ++ground.wallHits;
                char extra[64]{};
                std::snprintf(extra, sizeof(extra), "flat=%.2f limit=%.2f", static_cast<double>(flat),
                              static_cast<double>(limit));
                Log("WallHit", tick, view.center, extra);
            }
        }
    }
    // 壁から内へ落ちる雷：プレイヤーの方角の壁から。壁のそば（coilWallBoltBand の内）にいれば足もとを狙い、
    // 離れていれば壁のそばの地面へ落ちて見せるだけ。
    if (arena.wallRise < 1.0f || SerpentArena::Coiling(arena.move))
        return;
    ground.wallBoltClock -= dt;
    if (ground.wallBoltClock > 0.0f)
        return;
    ground.wallBoltClock = RandomRange(ground, std::max(serpent.coilWallBoltMinSeconds, 0.5f),
                                       std::max(serpent.coilWallBoltMaxSeconds, serpent.coilWallBoltMinSeconds));
    const int slot = FreeStrike(ground);
    if (slot < 0)
        return;
    const float band = std::max(serpent.coilWallBoltBand, 1.0f);
    const bool near = flat > serpent.coilRadius - band;
    const float angle = std::atan2(out.z, out.x) + (near ? 0.0f : RandomRange(ground, -0.3f, 0.3f));
    const float radius = near ? std::min(flat, limit) : RandomRange(ground, serpent.coilRadius - band, limit);
    const Vec3 axis{std::cos(angle), 0.0f, std::sin(angle)};
    Vec3 target = Add(center, Scale(axis, radius));
    target.y = GroundAt(world, view, target.x, target.z, view.center.y, view.center.y);
    Vec3 origin = Add(center, Scale(axis, serpent.coilRadius));
    origin.y = GroundAt(world, view, origin.x, origin.z, view.center.y, view.center.y) + serpent.coilWallBoltHeight;
    SerpentGroundStrike& strike = ground.strikes[slot];
    strike = {};
    strike.active = true;
    strike.source = SerpentStrikeSource::Wall;
    strike.target = target;
    strike.origin = origin;
    strike.delay = 0.0f;
    strike.strikeIn = std::max(serpent.coilWallBoltLeader, 0.02f);
    char extra[64]{};
    std::snprintf(extra, sizeof(extra), "near=%d radius=%.1f", static_cast<int>(near), static_cast<double>(radius));
    Log("WallBolt", tick, target, extra);
}

// ---- 逆吸い

// 口へ引かれる煙の筋（見た目だけ）：from から口へ。
void InhalePuff(Serpent& serpent, Vec3 from) {
    const int slot = FreeMist(serpent);
    if (slot < 0)
        return;
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentMist& mist = serpent.state.mists[slot];
    mist = {};
    mist.phase = SerpentMistPhase::Fly;
    mist.position = from;
    mist.radius = std::max(serpent.breathPuffRadius, 0.3f) * 0.9f;
    mist.look = SerpentMistLook::Wisp;
    mist.serial = ++ground.mistSerial + 0x40000000u;
    ground.mists[slot] = {};
    ground.mists[slot].kind = SerpentGroundMistKind::Inhale;
    ground.mists[slot].from = from;
    ground.mists[slot].flight = kInhaleFlightSeconds;
}

MoveResult StepReverse(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt,
                       uint64_t tick, Vec3& travel, bool& watch) {
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const bool hasPlayer = view.player != nullptr;
    const float rear = std::max(serpent.reverseRearMeters, 0.0f);
    switch (arena.move) {
    case SerpentArenaMove::ReverseMove: {
        // 吸う所：プレイヤーから頭の側へ reverseDistance、地面から reverseHeight（プレイヤーを追って動く）。
        if (hasPlayer) {
            const Vec3 feet = Feet(world, view);
            const Vec3 toHead = Normalize(Flat(Difference(state.headPosition, feet)), Vec3{1.0f, 0.0f, 0.0f});
            const float reach = std::max(serpent.reverseDistance, 1.0f);
            ground.reversePost = KeepInsideCoil(serpent, feet, Add(feet, Scale(toHead, reach)), reach);
            ground.reversePost.y = feet.y + std::max(serpent.reverseHeight, 0.0f);
        }
        const Vec3 to = Difference(ground.reversePost, state.headPosition);
        const float distance = Length(to);
        if (arena.moveSeconds < 0.5f * dt)
            ground.approachLimit = ApproachLimit(distance, serpent.reverseMoveSpeed, serpent.reverseMoveSeconds);
        SerpentArena::Steer(serpent, Normalize(to, state.headForward),
                            std::min(serpent.reverseMoveSpeed, std::max(distance * 2.0f, 4.0f)), 2.0f, dt);
        watch = hasPlayer;
        if (distance > 3.0f && arena.moveSeconds < ground.approachLimit)
            return MoveResult::Continue;
        ground.reversePost = state.headPosition;
        ground.reverseFacing = Normalize(Flat(Difference(hasPlayer ? view.center : CenterOf(serpent, 0.0f),
                                                         state.headPosition)),
                                         Normalize(Flat(state.headForward), Vec3{0.0f, 0.0f, 1.0f}));
        Log("ReverseOpen", tick, state.headPosition, "");
        EnterMove(serpent, SerpentArenaMove::ReverseOpen, tick);
        return MoveResult::Continue;
    }
    case SerpentArenaMove::ReverseOpen: {
        // 首を引いて口を開ける（予備）。吸い込みの強さを少し上げる（口のまわりの煙が動き始める）。
        const float progress = Clamp01(arena.moveSeconds / std::max(serpent.reverseOpenSeconds, 0.05f));
        const float pull = rear * VectorMath::EaseOut(progress);
        HeadTo(serpent, Add(Add(ground.reversePost, Scale(ground.reverseFacing, -pull)), Vec3{0.0f, 0.5f * pull, 0.0f}),
               dt);
        travel = ground.reverseFacing;
        state.inhale = 0.3f * progress;
        state.inhaleAxis = ground.reverseFacing;
        state.inhaleMouth = Mouth(serpent);
        state.inhaleFloor = hasPlayer ? Feet(world, view).y : IslandGround(world, serpent, view);
        if (arena.moveSeconds + kTiny < serpent.reverseOpenSeconds)
            return MoveResult::Continue;
        ground.reverseTaken = 0.0f;
        ground.reverseBit = false;
        ground.reversePuffClock = 0.0f;
        Log("ReverseBegin", tick, state.headPosition, "");
        EnterMove(serpent, SerpentArenaMove::ReverseInhale, tick);
        return MoveResult::Continue;
    }
    case SerpentArenaMove::ReverseInhale: {
        // 口をプレイヤーへゆっくり向け直しながら吸う（頭は引いた所で止める）。
        if (hasPlayer) {
            const Vec3 desired = Normalize(Flat(Difference(view.center, state.headPosition)), ground.reverseFacing);
            const float most = std::max(serpent.reverseTurnDegrees, 0.0f) * VectorMath::kRadiansPerDegree * dt;
            const float angle = std::acos(std::clamp(Dot(ground.reverseFacing, desired), -1.0f, 1.0f));
            ground.reverseFacing = angle <= most || angle <= kTiny
                                       ? desired
                                       : Normalize(VectorMath::TurnToward(ground.reverseFacing, desired, most / angle),
                                                   desired);
        }
        HeadTo(serpent, Add(Add(ground.reversePost, Scale(ground.reverseFacing, -rear)), Vec3{0.0f, 0.5f * rear, 0.0f}),
               dt);
        travel = ground.reverseFacing;
        const Vec3 mouth = Mouth(serpent);
        state.inhale = std::min(1.0f, state.inhale + dt / kInhaleFadeSeconds);
        state.inhaleAxis = ground.reverseFacing;
        state.inhaleMouth = mouth;
        state.inhaleFloor = hasPlayer ? Feet(world, view).y : IslandGround(world, serpent, view);
        bool inside = false;
        if (hasPlayer) {
            const Vec3 to = Flat(Difference(view.center, mouth));
            const float distance = Length(to);
            const float cosine = distance > kTiny ? Dot(to, ground.reverseFacing) / distance : 1.0f;
            inside = distance <= serpent.reverseRange &&
                     cosine >= std::cos(serpent.reverseHalfAngle * VectorMath::kRadiansPerDegree);
            if (inside && distance > kTiny) {
                // 引き寄せる（口に近いほど強い）。食らいの吹き飛びの間は、その動きに任せる。
                const float close = 1.0f - Clamp01(distance / std::max(serpent.reverseRange, 1.0f));
                const float pull =
                    std::max(serpent.reversePull, 0.0f) * Lerp(1.0f, std::max(serpent.reversePullNearScale, 1.0f), close);
                if (view.player->recoilFramesLeft == 0)
                    PlayerRules::AddRecoil(*view.player, Scale(to, -1.0f / distance), pull * dt, 1);
                // ひょうたんの霧を奪う。
                if (view.gourd != nullptr) {
                    const float take = std::min(std::max(serpent.reverseDrainPerSecond, 0.0f) * dt,
                                                GourdRules::GetSmoke(*view.gourd));
                    if (take > 0.0f && GourdRules::TryConsumeSmoke(*view.gourd, take)) {
                        ground.reverseTaken += take;
                        ground.smokeStolen += take;
                    }
                }
                // 口まで引かれたら噛まれる（吸い込みはそこで終わる）。
                if (!ground.reverseBit && distance <= serpent.reverseBiteMeters) {
                    ground.reverseBit = Hurt(view, serpent.reverseBiteDamage, mouth, PlayerDamageKind::Knockback,
                                             serpent.reverseBiteKnockback);
                    if (ground.reverseBit) {
                        ++ground.reverseBites;
                        PlayerRules::ShapeKnockback(*view.player, kBiteBlow);
                        NoteBlow(serpent, SerpentBlow::Bite, mouth, PushFrom(view, mouth));
                        GameSound::PlayAt(Se::BossSlashImpact, SoundAt(mouth));
                        Impact(world, serpent, serpent.feelBittenTrauma, serpent.feelBittenStopFrames);
                        Log("ReverseBite", tick, view.center, "");
                        EnterMove(serpent, SerpentArenaMove::ReverseRecover, tick);
                        return MoveResult::Continue;
                    }
                }
            }
        }
        // 見た目：口へ引かれる煙の筋（中にいればプレイヤーのまわりから、いなければ吸い込みの範囲の中から）。
        ground.reversePuffClock -= dt;
        if (serpent.reversePuffSeconds > 0.0f && ground.reversePuffClock <= 0.0f) {
            ground.reversePuffClock += std::max(serpent.reversePuffSeconds, 0.03f);
            const float angle = RandomRange(ground, -serpent.reverseHalfAngle, serpent.reverseHalfAngle);
            const float reach = RandomRange(ground, 0.4f, 1.0f) * serpent.reverseRange;
            Vec3 from = inside ? Add(view.center, Vec3{RandomRange(ground, -kInhaleSpread, kInhaleSpread),
                                                       RandomRange(ground, 0.5f, 3.0f),
                                                       RandomRange(ground, -kInhaleSpread, kInhaleSpread)})
                               : Add(mouth, Scale(Yawed(ground.reverseFacing, angle), reach));
            if (!inside)
                from.y = mouth.y + RandomRange(ground, -4.0f, 1.0f);
            InhalePuff(serpent, from);
        }
        if (arena.moveSeconds + kTiny < serpent.reverseSeconds)
            return MoveResult::Continue;
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "taken=%.2f mouthHits=%d", static_cast<double>(ground.reverseTaken),
                      ground.reverseMouthHits);
        Log("ReverseEnd", tick, state.headPosition, extra);
        EnterMove(serpent, SerpentArenaMove::ReverseRecover, tick);
        return MoveResult::Continue;
    }
    case SerpentArenaMove::ReverseRecover: {
        const float progress = Clamp01(arena.moveSeconds / std::max(serpent.reverseRecoverSeconds, 0.05f));
        const float pull = rear * (1.0f - VectorMath::Smoothstep(progress));
        HeadTo(serpent, Add(Add(ground.reversePost, Scale(ground.reverseFacing, -pull)), Vec3{0.0f, 0.5f * pull, 0.0f}),
               dt);
        travel = ground.reverseFacing;
        if (arena.moveSeconds + kTiny < serpent.reverseRecoverSeconds)
            return MoveResult::Continue;
        // 口へ当てて崩れが決まっていれば、ここで崩れる。
        return arena.downPending ? MoveResult::DownHere : MoveResult::Done;
    }
    default: return MoveResult::Done;
    }
}

} // namespace

void Begin(Serpent& serpent) {
    SerpentGroundRuntime& ground = serpent.ground;
    ground = {};
    ground.random = static_cast<uint32_t>(std::max(1, serpent.attackSeed)) ^ 0x9E3779B9u;
    ground.nextSeconds = std::max(serpent.groundFirstSeconds, 0.0f);
}

bool Busy(const Serpent& serpent) { return serpent.ground.attack != SerpentGroundAttack::None; }

bool Calling(const Serpent& serpent) {
    const SerpentGroundRuntime& ground = serpent.ground;
    return (ground.attack == SerpentGroundAttack::Bolts || ground.attack == SerpentGroundAttack::ChaseBolts) &&
           ground.cloudLeft > 0.0f;
}

float CircleFire(const Serpent& serpent) {
    const SerpentGroundRuntime& ground = serpent.ground;
    if (Calling(serpent) || ground.flareLeft > 0.0f)
        return 1.0f;
    return ground.attack == SerpentGroundAttack::Mists && ground.mistsLeft > 0 ? kCircleAttackFire : -1.0f;
}

bool Special(SerpentArenaMove move) {
    return move != SerpentArenaMove::Circle && move != SerpentArenaMove::Down && move != SerpentArenaMove::Flee;
}

void Finish(Serpent& serpent, float delay, bool chain) {
    SerpentGroundRuntime& ground = serpent.ground;
    // 連携：最後まで出し切った技に続きが決めてあれば、間を空けずに続ける（崩れ・巻き付きで止めた時は続けない）。
    if (chain && ground.comboAfter != SerpentGroundAttack::None) {
        ground.comboNext = ground.comboAfter;
        ++ground.combos;
        delay = std::max(serpent.comboGapSeconds, 0.0f);
        GameLog::InfoBounded<160>("Serpent", "GroundCombo tick=%llu from=%s to=%s",
                                  static_cast<unsigned long long>(serpent.tick), AttackName(ground.attack),
                                  AttackName(ground.comboNext));
    }
    ground.comboAfter = SerpentGroundAttack::None;
    ground.attack = SerpentGroundAttack::None;
    ground.attackSeconds = 0.0f;
    ground.mistsLeft = 0;
    // 溜めていた玉は吐かずに薄れさせる。
    for (size_t slot = 0; slot < kSerpentMistCapacity; ++slot) {
        if (ground.mists[slot].kind == SerpentGroundMistKind::Held &&
            serpent.state.mists[slot].phase == SerpentMistPhase::Fly)
            EnterMist(serpent.state.mists[slot], SerpentMistPhase::Fade);
    }
    // 追う雷が落ち切るまでの秒を足す（咆哮が決める）。
    Schedule(serpent, delay + ground.extraDelay);
    ground.extraDelay = 0.0f;
}

void Cancel(Serpent& serpent) {
    SerpentGroundRuntime& ground = serpent.ground;
    for (SerpentGroundStrike& strike : ground.strikes)
        strike.active = false;
    for (SerpentGroundRunner& runner : ground.runners)
        runner.active = false;
    ground.cloudLeft = 0.0f;
    ground.comboNext = SerpentGroundAttack::None;
    serpent.state.inhale = 0.0f;
    Finish(serpent, serpent.groundFirstSeconds, false);
}

SerpentArenaMove Step(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt,
                      uint64_t tick) {
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentArenaRuntime& arena = serpent.arena;
    ground.tremor = 0.0f;
    // 演出が止めている間は、戦いの時計を進めない（最初の技までの間は、プレイヤーが動けるようになってから数える）。
    if (ground.holdTicks > 0)
        --ground.holdTicks;
    else
        ground.seconds += dt;
    ground.contactGuard = std::max(0.0f, ground.contactGuard - dt);
    ground.flareLeft = std::max(0.0f, ground.flareLeft - dt);
    // 出ている雷（予兆・閃光・残り）と、雲の光・落雷・煙の玉を進める。
    SerpentAttacks::StepShow(serpent, dt, tick);
    StepCloud(serpent, dt, tick);
    StepStrikes(world, serpent, view, dt, tick);
    StepRunners(world, serpent, view, dt, tick);
    StepWall(world, serpent, view, dt, tick);
    StepMistAttack(world, serpent, view, dt, tick);
    StepMists(world, serpent, view, dt, tick);
    StepFireSpots(world, serpent, dt);
    // 吸い込みの強さ：逆吸いの間は StepReverse が上げる。それ以外は下げる。
    const SerpentArenaMove now = arena.move;
    if (now != SerpentArenaMove::ReverseOpen && now != SerpentArenaMove::ReverseInhale)
        serpent.state.inhale = std::max(0.0f, serpent.state.inhale - dt / kInhaleFadeSeconds);
    // ブレスの見た目の強さ：吐いている間は StepBreath が上げる。それ以外は下げる。
    if (now != SerpentArenaMove::BreathSweep)
        serpent.state.breath = std::max(0.0f, serpent.state.breath - dt / kBreathOffSeconds);
    // 体じゅうの火：突進で横切る間だけ。
    serpent.state.surge = now == SerpentArenaMove::DashCross
                              ? std::min(1.0f, serpent.state.surge + dt / kSurgeInSeconds)
                              : std::max(0.0f, serpent.state.surge - dt / kSurgeOutSeconds);
    // 体の光：落雷・追う雷の予備の間と、雷の噛みつきの構えの間に上げ、終わったら下げる。
    const bool thunder = ground.attack == SerpentGroundAttack::Bite && ground.biteKind == SerpentBiteKind::Thunder &&
                         (now == SerpentArenaMove::BiteApproach || now == SerpentArenaMove::BiteCoil ||
                          now == SerpentArenaMove::BiteLunge);
    if (ground.attack == SerpentGroundAttack::Bolts && StrikesPending(ground)) {
        const float call = std::max(serpent.groundBoltCallSeconds, 0.05f);
        ground.charge = std::max(ground.charge, Clamp01(ground.attackSeconds / call));
    } else if (ground.attack == SerpentGroundAttack::ChaseBolts && StrikesPending(ground)) {
        const float call = std::max(serpent.chaseCallSeconds, 0.05f);
        ground.charge = std::max(ground.charge, Clamp01(ground.attackSeconds / call));
    } else if (thunder) {
        ground.charge = std::max(ground.charge, Clamp01(ground.attackSeconds / std::max(serpent.runnerChargeSeconds, 0.05f)));
    } else {
        ground.charge = std::max(0.0f, ground.charge - dt / kChargeFallSeconds);
    }
    serpent.state.charge = std::max(serpent.state.charge, ground.charge);

    if (arena.move == SerpentArenaMove::Flee) {
        ground.attack = SerpentGroundAttack::None;
        return SerpentArenaMove::Circle;
    }
    if (ground.attack != SerpentGroundAttack::None) {
        ground.attackSeconds += dt;
        // 追う雷は咆哮の動きから入る（吠えている間は、まだ雷を組んでいない。動きが終わった時に Finish される）。
        const bool strikes = ground.attack == SerpentGroundAttack::Bolts ||
                             (ground.attack == SerpentGroundAttack::ChaseBolts && arena.move == SerpentArenaMove::Circle);
        const bool done = (strikes && !StrikesPending(ground)) ||
                          (ground.attack == SerpentGroundAttack::Mists && !MistsPending(serpent));
        if (done) {
            Count(tick, ground, AttackName(ground.attack));
            // 煙火弾を決めた回数だけ吐き終えたら、突きまでの短い間。まだなら、次の煙火弾までの間。
            const bool strikeNext = ground.attack == SerpentGroundAttack::Mists &&
                                    ground.bombVolleys >= std::max(serpent.groundBombVolleys, 1);
            Finish(serpent, strikeNext ? serpent.groundStrikeAfterSeconds : serpent.groundIntervalSeconds, true);
        }
        return SerpentArenaMove::Circle;
    }
    if (arena.move != SerpentArenaMove::Circle || arena.downPending || view.player == nullptr ||
        ground.seconds < ground.nextSeconds)
        return SerpentArenaMove::Circle;
    const bool followUp = ground.comboNext != SerpentGroundAttack::None;
    const SerpentGroundAttack attack = Choose(serpent);
    ground.lastAttack = attack;
    const bool strike = attack == SerpentGroundAttack::Bite || attack == SerpentGroundAttack::Dash;
    if (attack == SerpentGroundAttack::Mists) {
        ++ground.bombVolleys;
    } else if (strike) {
        ground.bombVolleys = 0;
        ++ground.cycles;
        ground.strikeRepeats = attack == ground.lastStrike ? ground.strikeRepeats + 1 : 1;
        ground.lastStrike = attack;
    }
    ground.attack = attack;
    ground.attackSeconds = 0.0f;
    char extra[96]{};
    std::snprintf(extra, sizeof(extra), "attack=%s distance=%.1f health=%.2f", AttackName(attack),
                  static_cast<double>(HeadDistance(serpent, view)),
                  static_cast<double>(SerpentArena::HealthFraction(serpent)));
    Log("Attack", tick, serpent.state.headPosition, extra);
    // 連携（後半）：突きの後に、もう一方の突きを間を空けずに続けるかを、始める時に決める（続きの突きからは続けない）。
    if (strike && !followUp && serpent.arena.coiled && Random01(ground) < Clamp01(serpent.comboShare))
        ground.comboAfter =
            attack == SerpentGroundAttack::Bite ? SerpentGroundAttack::Dash : SerpentGroundAttack::Bite;
    switch (attack) {
    case SerpentGroundAttack::Bolts: StartBolts(world, serpent, view, tick); return SerpentArenaMove::Circle;
    case SerpentGroundAttack::Mists:
        StartMists(serpent, tick);
        return SerpentArenaMove::Circle;
    case SerpentGroundAttack::Bite: {
        ground.lastBiteSeconds = ground.seconds;
        ground.biteHit = false;
        ground.biteKind = ChooseBite(serpent);
        ++ground.bites;
        char kind[48]{};
        std::snprintf(kind, sizeof(kind), "kind=%s", BiteKindName(ground.biteKind));
        Log("BiteKind", tick, serpent.state.headPosition, kind);
        return SerpentArenaMove::BiteApproach;
    }
    case SerpentGroundAttack::Breath:
        ground.lastBreathSeconds = ground.seconds;
        ground.breathTaken = 0.0f;
        ++ground.breaths;
        return SerpentArenaMove::BreathMove;
    case SerpentGroundAttack::ChaseBolts:
        // 咆哮から入る（吠え終えた時に、追う雷を落とし始める）。
        ground.lastChaseSeconds = ground.seconds;
        ground.cycles = 0;
        ground.roared = false;
        ground.roarArrived = false;
        return SerpentArenaMove::RoarFace;
    case SerpentGroundAttack::Reverse:
        ground.lastReverseSeconds = ground.seconds;
        ground.reverseTaken = 0.0f;
        ground.reverseMouthHits = 0;
        ground.reverseBit = false;
        ++ground.reverses;
        return SerpentArenaMove::ReverseMove;
    case SerpentGroundAttack::Dash:
        ground.lastDashSeconds = ground.seconds;
        ground.dashHit = false;
        ground.dashOut = false;
        ++ground.dashes;
        return SerpentArenaMove::DashCoil;
    default: return SerpentArenaMove::Circle;
    }
}

MoveResult StepMove(HIKARI::WorldView& world, Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick,
                    Vec3& travel, bool& watch) {
    SerpentGroundRuntime& ground = serpent.ground;
    SerpentArenaRuntime& arena = serpent.arena;
    SerpentState& state = serpent.state;
    const bool hasPlayer = view.player != nullptr;
    travel = state.headForward;
    watch = false;
    switch (arena.move) {
    case SerpentArenaMove::BiteApproach: {
        // 構える所：口先が、プレイヤーから頭の側へ groundBiteReach の所に来る所（頭の位置は、そこから口先までの
        // 長さだけ後ろ）。地面から groundBiteRearHeight（プレイヤーを追って動く）。
        if (hasPlayer) {
            const Vec3 feet = Feet(world, view);
            const Vec3 toHead = Normalize(Flat(Difference(state.headPosition, feet)), Vec3{1.0f, 0.0f, 0.0f});
            const float reach = std::max(serpent.groundBiteReach, 1.0f) + std::max(serpent.arenaSnoutMeters, 0.0f);
            ground.bitePost = KeepInsideCoil(serpent, feet, Add(feet, Scale(toHead, reach)), reach);
            ground.bitePost.y = feet.y + std::max(serpent.groundBiteRearHeight, 0.0f);
        }
        const Vec3 to = Difference(ground.bitePost, state.headPosition);
        const float distance = Length(to);
        if (arena.moveSeconds < 0.5f * dt)
            ground.approachLimit =
                ApproachLimit(distance, serpent.groundBiteApproachSpeed, serpent.groundBiteApproachSeconds);
        const float speed = std::min(serpent.groundBiteApproachSpeed, std::max(distance * 2.0f, 4.0f));
        SerpentArena::Steer(serpent, Normalize(to, state.headForward), speed, 2.0f, dt);
        watch = hasPlayer;
        if (distance <= 3.0f || arena.moveSeconds >= ground.approachLimit) {
            // 構える：頭のすぐ後ろを首にして、ここからは首の姿勢で動く。
            const Vec3 ahead = Normalize(Flat(state.headForward), Vec3{0.0f, 0.0f, 1.0f});
            ground.biteFrom = state.headPosition;
            ground.biteFacing = hasPlayer ? Normalize(Flat(Difference(view.center, state.headPosition)), ahead) : ahead;
            ground.biteSide = Random01(ground) < 0.5f ? -1.0f : 1.0f;
            ground.biteTugs = 0;
            const bool posed = SerpentMotion::BeginNeck(serpent, std::max(serpent.groundBiteNeckMeters, 1.0f));
            char extra[64]{};
            std::snprintf(extra, sizeof(extra), "posed=%d neck=%.1f", static_cast<int>(posed),
                          static_cast<double>(serpent.neck.length));
            Log("BiteRear", tick, state.headPosition, extra);
            EnterMove(serpent, SerpentArenaMove::BiteCoil, tick);
        }
        return MoveResult::Continue;
    }
    case SerpentArenaMove::BiteCoil: {
        // 首をもたげて引く（予備）：頭が後ろと上へ下がり、余った首が上と横へたわんで S 字になる。引き切ったら構えた
        // まま止まり（止め絵にせず、ゆっくり引き続ける）、終わりに小さく震えてから飛びかかる。遅らせる噛みつきは、
        // 止まる間に頭を前へ小さく出して（誘い）、さらに待つ。
        const float rearSeconds = std::max(serpent.groundBiteCoilSeconds, 0.05f);
        const float delay = ground.biteKind == SerpentBiteKind::Delayed ? std::max(serpent.biteDelaySeconds, 0.0f) : 0.0f;
        const float hold = std::max(serpent.groundBiteHoldSeconds, 0.0f) + delay;
        const float t = arena.moveSeconds;
        if (hasPlayer) {
            const Vec3 desired = Normalize(Flat(Difference(view.center, ground.biteFrom)), ground.biteFacing);
            ground.biteFacing = TurnFlat(ground.biteFacing, desired,
                                         std::max(serpent.groundBiteTrackDegrees, 0.0f) * VectorMath::kRadiansPerDegree * dt);
        }
        const float rear = SettleOut(t / rearSeconds, kRearOvershoot);
        const float held = std::max(t - rearSeconds, 0.0f);
        const float creep = kHoldCreep * held;
        const float left = rearSeconds + hold - t;
        const float tremble = left < kTrembleSeconds ? 1.0f - std::max(left, 0.0f) / kTrembleSeconds : 0.0f;
        float feint = 0.0f;
        if (delay > 0.0f && held > 0.0f)
            feint = std::max(serpent.biteFeintMeters, 0.0f) * std::sin(VectorMath::kPi * Clamp01(held / std::min(0.35f, delay)));
        const Vec3 side{-ground.biteFacing.z, 0.0f, ground.biteFacing.x};
        const float back = std::max(serpent.groundBiteRearMeters, 0.0f) * rear + creep - feint;
        const float up = std::max(serpent.groundBiteRearRise, 0.0f) * rear + 0.3f * creep;
        const Vec3 at = Add(Add(ground.biteFrom, Add(Scale(ground.biteFacing, -back), Vec3{0.0f, up, 0.0f})),
                            Scale(side, kTrembleMeters * tremble * std::sin(VectorMath::kTau * kTrembleRate * t)));
        // 頭は、プレイヤーを見下ろす。
        const Vec3 level = Normalize(Add(ground.biteFacing, Vec3{0.0f, -0.4f, 0.0f}), ground.biteFacing);
        const Vec3 look = hasPlayer ? Normalize(Difference(BodyOf(view), at), level) : level;
        const float shape = Clamp01(rear);
        SerpentMotion::PoseHead(serpent, at, look, std::max(serpent.groundBiteNeckLift, 0.0f) * shape,
                                std::max(serpent.groundBiteNeckSide, 0.0f) * ground.biteSide * shape, dt);
        travel = look;
        if (t + kTiny < rearSeconds + hold)
            return MoveResult::Continue;
        // 飛びかかる所：口先が、いまプレイヤーがいる所の先 groundBiteOvershoot の地面を叩く。頭は地面に載る高さで
        // 止まる（地面には刺さらない・潜らない）。
        const Vec3 feet = hasPlayer ? Feet(world, view) : Add(state.headPosition, Scale(ground.biteFacing, 30.0f));
        const Vec3 lunge = Normalize(Flat(Difference(feet, state.headPosition)), ground.biteFacing);
        Vec3 point = Add(feet, Scale(lunge, std::max(serpent.groundBiteOvershoot, 0.0f)));
        point.y = GroundAt(world, view, point.x, point.z, feet.y, feet.y);
        const Vec3 tip = Add(point, Vec3{0.0f, HeadRest(serpent), 0.0f});
        const Vec3 line = Normalize(Difference(tip, state.headPosition), lunge);
        const Vec3 target = Difference(tip, Scale(line, std::max(serpent.arenaSnoutMeters, 0.0f)));
        ground.biteGround = point;
        ground.biteTarget = target;
        ground.biteFrom = state.headPosition;
        ground.biteSlide = lunge;
        ground.biteDir = line;
        ground.biteSpeed = 0.0f;
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "target=(%.2f,%.2f,%.2f) length=%.2f", static_cast<double>(target.x),
                      static_cast<double>(target.y), static_cast<double>(target.z),
                      static_cast<double>(Length(Difference(target, state.headPosition))));
        Log("BiteLunge", tick, state.headPosition, extra);
        GameSound::PlayAt(Se::BossDash, SoundAt(state.headPosition));
        EnterMove(serpent, SerpentArenaMove::BiteLunge, tick);
        return MoveResult::Continue;
    }
    case SerpentArenaMove::BiteLunge: {
        // 飛びかかる：止まった所から一気に速さを上げ、落とさずに地面を叩く（首が伸び切れば、胸が引きずられて
        // 胴がついて来る）。
        const float top = std::max(serpent.groundBiteLungeSpeed, 1.0f);
        ground.biteSpeed = std::min(ground.biteSpeed + std::max(serpent.groundBiteLungeAcceleration, 1.0f) * dt, top);
        const Vec3 to = Difference(ground.biteTarget, state.headPosition);
        const float distance = Length(to);
        const float step = ground.biteSpeed * dt;
        const bool arrived = distance <= step;
        const Vec3 direction = Normalize(to, ground.biteDir);
        const Vec3 at = arrived ? ground.biteTarget : Add(state.headPosition, Scale(direction, step));
        SerpentMotion::PoseHead(serpent, at, direction, std::max(serpent.groundBiteNeckLift, 0.0f), 0.0f, dt);
        travel = direction;
        if (hasPlayer && !ground.biteHit && HeadTouches(serpent, view, serpent.groundBiteHitRadius)) {
            ground.biteHit = Hurt(view, serpent.groundBiteDamage, ground.biteFrom, PlayerDamageKind::Knockback,
                                  serpent.groundBiteKnockback);
            if (ground.biteHit) {
                ++ground.biteHits;
                // 噛まれて飛んだ所へ、刺さった頭がすぐ重ねて当たらない。
                ground.contactGuard = std::max(ground.contactGuard, serpent.groundBiteStuckSeconds + kBittenContactGrace);
                PlayerRules::ShapeKnockback(*view.player, kBiteBlow);
                NoteBlow(serpent, SerpentBlow::Bite, SerpentArena::Snout(serpent), ground.biteSlide);
                Impact(world, serpent, serpent.feelBittenTrauma, serpent.feelBittenStopFrames);
                GameSound::PlayAt(Se::BossSlashImpact, SoundAt(state.headPosition));
                Log("BiteHit", tick, state.headPosition, "");
            }
        }
        if (arrived || arena.moveSeconds > 3.0f) {
            char extra[96]{};
            std::snprintf(extra, sizeof(extra), "hit=%d seconds=%.2f speed=%.1f", static_cast<int>(ground.biteHit),
                          static_cast<double>(arena.moveSeconds), static_cast<double>(ground.biteSpeed));
            Log("BiteImpact", tick, state.headPosition, extra);
            ground.biteDir = direction;
            ++state.slamSerial;
            state.slamScale = 1.0f;
            state.slamAt = ground.biteGround;
            if (ground.biteKind == SerpentBiteKind::Thunder)
                StartRunners(world, serpent, view, ground.biteGround, ground.biteSlide, tick);
            // 叩きつけた所に火を残す（吸える）。火球と煙の塊は上げない（伏せた頭が隠れる）。衝撃は、見た目の衝撃の輪・
            // 土くれ・止め・揺れで見せる。
            if (serpent.groundBitePoolRadius > 0.0f)
                BurnFieldAccess::PaintDisc(world, ground.biteGround, serpent.groundBitePoolRadius,
                                           serpent.groundBitePoolSeconds);
            ++state.blastSerial;
            state.blastAt = ground.biteGround;
            GameSound::PlayAt(Se::BossHeavyBodyfall, SoundAt(ground.biteGround));
            if (!ground.biteHit) {
                NoteNear(serpent, view, ground.biteGround, serpent.feelBiteImpactMeters * kSlamStopShare);
                ImpactNear(world, serpent, view, serpent.feelBiteImpactTrauma, serpent.feelBiteImpactMeters);
                // すぐそばに叩きつけた時は、当たらなくても短く止める（重さ）。
                if (hasPlayer && HeadDistance(serpent, view) <= serpent.feelBiteImpactMeters * kSlamStopShare)
                    Impact(world, serpent, 0.0f, kSlamStopFrames);
            }
            // 叩きつけた勢いが、首から尾へ波になって伝わる。
            SerpentSway::Ripple(serpent, ground.biteSlide, kStuckRippleScale);
            EnterMove(serpent, SerpentArenaMove::BiteStuck, tick);
        }
        return MoveResult::Continue;
    }
    case SerpentArenaMove::BiteStuck: {
        // 叩きつけて伏せる：頭は地面に載り（潜らない）、体が後ろから押し上がって首が詰まる。そのあと、起きようとして
        // 引いては戻される（もがく。主な撃ちどころ）。叩いた所には火が残っている。
        const float t = arena.moveSeconds;
        const float surgeSeconds = std::max(serpent.groundBiteSurgeSeconds, 0.05f);
        if (t < surgeSeconds)
            SerpentMotion::AdvanceChest(serpent, std::max(serpent.groundBiteSurgeMeters, 0.0f) * 2.0f *
                                                     (1.0f - t / surgeSeconds) / surgeSeconds * dt);
        const float period = std::max(serpent.groundBiteTugSeconds, 0.2f);
        const float since = t - kStuckRestSeconds;
        float tug = 0.0f;
        if (since > 0.0f) {
            const int index = static_cast<int>(since / period);
            const float phase = since / period - static_cast<float>(index);
            if (phase < kTugPullShare)
                tug = VectorMath::EaseOut(phase / kTugPullShare);
            else if (phase < kTugPullShare + kTugSnapShare)
                tug = 1.0f - VectorMath::Smoothstep((phase - kTugPullShare) / kTugSnapShare);
            // 戻された時に、小さく揺れる。
            const int snapped = index + (phase >= kTugPullShare ? 1 : 0);
            if (snapped > ground.biteTugs) {
                ground.biteTugs = snapped;
                ImpactNear(world, serpent, view, kTugTrauma, serpent.feelBiteImpactMeters);
            }
        }
        // 叩きつけた勢いのあと、頭が顎から地面へ伏せる：向きは、飛びかかった向き（水平）から少し下。口先は叩いた所の
        // 上（地面に載る高さ）に残す。重さで行き過ぎてから収まる。
        ground.biteTug = tug;
        const float lie = SettleOut(t / kStuckLieSeconds, kStuckLieOver);
        const Vec3 rest = Normalize(Add(ground.biteSlide, Vec3{0.0f, -kStuckRestTilt, 0.0f}), ground.biteDir);
        const Vec3 lying = Normalize(Lerp(ground.biteDir, rest, lie), rest);
        const float snout = std::max(serpent.arenaSnoutMeters, 0.0f);
        const Vec3 tip = Add(ground.biteGround, Vec3{0.0f, HeadRest(serpent), 0.0f});
        const Vec3 at = Add(tip, Scale(lying, -snout - std::max(serpent.groundBiteTugMeters, 0.0f) * tug));
        const Vec3 facing = Turned(lying, std::max(serpent.groundBiteTugDegrees, 0.0f) * tug *
                                              std::sin(VectorMath::kTau * kTugWiggleRate * t));
        const float settle = VectorMath::Smoothstep(Clamp01(t / surgeSeconds));
        SerpentMotion::PoseHead(serpent, at, facing,
                                Lerp(std::max(serpent.groundBiteNeckLift, 0.0f), kStuckNeckLift, settle),
                                std::max(serpent.groundBiteNeckSide, 0.0f) * ground.biteSide * (0.4f + 0.6f * tug), dt);
        travel = facing;
        if (t + kTiny < serpent.groundBiteStuckSeconds)
            return MoveResult::Continue;
        // 起き上がり・崩れは、伏せた姿勢から続ける（頭の所と向きを、伏せた頭に合わせて覚え直す）。
        ground.biteTug = 0.0f;
        ground.biteDir = lying;
        ground.biteTarget = Difference(tip, Scale(lying, snout));
        if (arena.downPending)
            return MoveResult::DownHere;
        ImpactNear(world, serpent, view, kFreeTrauma, serpent.feelBiteImpactMeters);
        Log("BiteFree", tick, state.headPosition, "");
        EnterMove(serpent, SerpentArenaMove::BiteSlide, tick);
        return MoveResult::Continue;
    }
    case SerpentArenaMove::BiteSlide: {
        // 頭を起こす：重く動き出して上へ上がり、続いて後ろへ引き（弧を描く）、行き過ぎて収まる。起きたら頭を左右へ
        // 振って立て直す（ここまでが撃ちどころ）。そのあと、首の形をそのまま体にして外周へ戻る。
        const float t = arena.moveSeconds;
        const float freeSeconds = std::max(serpent.groundBiteFreeSeconds, 0.05f);
        const float shakeSeconds = std::max(serpent.groundBiteShakeSeconds, 0.0f);
        const float u = t / freeSeconds;
        const float out = HeaveOut(u / kFreeRiseShare, kFreeOvershoot);
        const float away = HeaveOut((u - kFreeBackDelay) / (1.0f - kFreeBackDelay), kFreeOvershoot);
        const float rise = std::max(serpent.groundBiteFreeMeters, 0.0f);
        const Vec3 at = Add(ground.biteTarget, Add(Scale(ground.biteSlide, -std::max(serpent.groundBiteFreeBack, 0.0f) * away),
                                                   Vec3{0.0f, rise * out, 0.0f}));
        // 向き：刺さった向きから、プレイヤーを見る向きへ起こす。
        const Vec3 level = hasPlayer ? Normalize(Difference(BodyOf(view), at), ground.biteSlide) : ground.biteSlide;
        Vec3 facing = Normalize(Lerp(ground.biteDir, level, VectorMath::Smoothstep(Clamp01(t / freeSeconds))), level);
        const float after = t - 0.6f * freeSeconds;
        if (after > 0.0f && shakeSeconds > 0.0f)
            facing = Turned(facing, std::max(serpent.groundBiteShakeDegrees, 0.0f) * (1.0f - Clamp01(after / shakeSeconds)) *
                                        std::sin(VectorMath::kTau * kShakeRate * after));
        SerpentMotion::PoseHead(serpent, at, facing,
                                Lerp(kStuckNeckLift, std::max(serpent.groundBiteNeckLift, 0.0f), Clamp01(out)),
                                std::max(serpent.groundBiteNeckSide, 0.0f) * ground.biteSide * 0.4f, dt);
        travel = facing;
        if (t + kTiny < freeSeconds + shakeSeconds)
            return MoveResult::Continue;
        SerpentMotion::EndNeck(serpent);
        return MoveResult::Done;
    }
    case SerpentArenaMove::BreathMove:
    case SerpentArenaMove::BreathRear:
    case SerpentArenaMove::BreathSweep:
    case SerpentArenaMove::BreathRecover: return StepBreath(world, serpent, view, dt, tick, travel, watch);
    case SerpentArenaMove::DashCoil:
    case SerpentArenaMove::DashCross: return StepDash(world, serpent, view, dt, tick, travel, watch);
    case SerpentArenaMove::ReverseMove:
    case SerpentArenaMove::ReverseOpen:
    case SerpentArenaMove::ReverseInhale:
    case SerpentArenaMove::ReverseRecover: return StepReverse(world, serpent, view, dt, tick, travel, watch);
    case SerpentArenaMove::RoarFace: return StepRoar(world, serpent, view, dt, tick, travel, watch);
    default: return MoveResult::Done;
    }
}

void StepContact(Serpent& serpent, const SerpentPlayerView& view, float dt, uint64_t tick) {
    (void)dt;
    SerpentGroundRuntime& ground = serpent.ground;
    const SerpentState& state = serpent.state;
    if (view.player == nullptr || ground.contactGuard > 0.0f || state.speed < kContactMinSpeed ||
        serpent.arena.move == SerpentArenaMove::Flee || serpent.neck.active ||
        SerpentArena::Coiling(serpent.arena.move) || state.spineCount == 0)
        return;
    // 低く通る体だけ（外周を回る高さの体は、プレイヤーの上を通る）。
    const Vec3 body = BodyOf(view);
    const float top = view.center.y + std::max(serpent.groundContactHeight, 0.0f);
    for (size_t index = 0; index < state.spineCount; ++index) {
        const Vec3 point = state.spine[index].position;
        if (point.y > top)
            continue;
        const float share = static_cast<float>(index) / static_cast<float>(std::max<size_t>(state.spineCount - 1, 1));
        const float radius = state.bodyRadius * Lerp(1.0f, kTailShare, share) + std::max(serpent.groundContactPad, 0.0f);
        if (Length(Difference(body, point)) > radius)
            continue;
        const bool hit = Hurt(view, serpent.groundContactDamage, point, PlayerDamageKind::Knockback,
                              serpent.groundContactKnockback);
        if (hit) {
            NoteBlow(serpent, SerpentBlow::Body, point, PushFrom(view, point));
            ++ground.contactHits;
            ground.contactGuard = std::max(serpent.groundContactGuardSeconds, 0.0f);
            ground.wallGuard = std::max(ground.wallGuard, ground.contactGuard);
            char extra[64]{};
            std::snprintf(extra, sizeof(extra), "index=%zu move=%s", index, SerpentArena::MoveName(serpent.arena.move));
            Log("Contact", tick, point, extra);
        }
        return;
    }
}

void Impact(HIKARI::WorldView& world, Serpent& serpent, float trauma, int stopFrames) {
    SerpentState& state = serpent.state;
    trauma = Clamp01(trauma);
    if (trauma > 0.0f) {
        if (serpent.ground.impactTick == serpent.tick && state.impactSerial != 0u) {
            state.impactTrauma = std::max(state.impactTrauma, trauma);
            ++state.impactSerial;
        } else {
            state.impactTrauma = trauma;
            ++state.impactSerial;
        }
        serpent.ground.impactTick = serpent.tick;
    }
    if (stopFrames > 0)
        (void)Feedback::RequestHitStop(world, kStopSource, kStopPriority, stopFrames,
                                       std::clamp(serpent.feelStopScale, 0.0f, 0.99f));
}

const char* AttackName(SerpentGroundAttack attack) {
    switch (attack) {
    case SerpentGroundAttack::None: return "None";
    case SerpentGroundAttack::Bolts: return "Bolts";
    case SerpentGroundAttack::Mists: return "Mists";
    case SerpentGroundAttack::Bite: return "Bite";
    case SerpentGroundAttack::Breath: return "Breath";
    case SerpentGroundAttack::Dash: return "Dash";
    case SerpentGroundAttack::ChaseBolts: return "ChaseBolts";
    case SerpentGroundAttack::Reverse: return "Reverse";
    }
    return "Unknown";
}

} // namespace Project_TD2_2::SerpentGround
