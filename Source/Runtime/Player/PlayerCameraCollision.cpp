#include "PlayerCameraInternal.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Extend/World.h"

// 壁・岩・地形へ潜らないカメラ：軸のずらしと視点までの距離を、球を投げて当たった所の手前まで縮める。
namespace Project_TD2_2::PlayerCameraDetail {
namespace {

// カメラがよけない物（プレイヤー・ボス）に当たった時、その向こうから投げ直す回数の上限（球を投げる回数の合計）。
// これでもよけない物に当たり続ける（ボスの中に軸がある等）時は、当たりなしとみなす（縮めない）。
constexpr int kCollisionCastTries = 3;
// 寄せるならしの間も、視点が当たった所（球が面に触れる所）より、球の半径のこの割合より奥へは行かせない。回した先に急に
// 柱が現れた時などに、ならしの数フレームの間、視点が面の向こうへ出て中が見えないように。
constexpr float kCollisionDeepShare = 0.5f;
// 縮める長さがこれ (m) より短くなり、当たりも無ければ 0 にする（何も無い所で、縮めない時の式・値に戻すため）。
constexpr float kCollisionSettleMeters = 1.0e-4f;
// これより短い長さ (m) へは球を投げない（向きが決まらない）。
constexpr float kCollisionMinimumReach = 1.0e-3f;
// 当たった所（球が面に触れる所）から、さらにこの長さ (m) 手前で止める。エンジンは出した姿勢の後にも、Gameplay Camera の
// CameraFollow の当たり（球 0.25 m・余白 0.08 m）で視点を押し戻すので、それより少し離して止め、二つが重なって視点が
// 二段に動かないようにする。
constexpr float kCollisionPadding = 0.1f;

// カメラがよけない物：プレイヤー自身・ボス（lockTarget）・いまロックしている物・ロックの候補（ボスの部位）。
// 物理の層は、この作品の当たり形がみな既定の層（1）で分けられないので、当たった物で見分ける。
bool PassesThrough(const Player& player, uint64_t self, uint64_t handle) {
    if (handle == self || handle == player.lockTargetHandle.value)
        return true;
    const auto boss = HIKARI::Extend::ObjectOf(player.lockTarget);
    if (boss.IsValid() && boss.GetHandle().value == handle)
        return true;
    for (size_t i = 0; i < player.lockCandidateCount; ++i) {
        if (player.lockCandidates[i].value == handle)
            return true;
    }
    return false;
}

// 球を from から direction（単位ベクトル）へ reach まで投げ、最初に当たった所の kCollisionPadding 手前までの長さ
// （当たらなければ reach）。触発体は当たりにしない。よけない物に当たったら、その物を除いて、その所から先を投げ直す
// （一度に除けるのは一つなので）。
float CastCamera(const HIKARI::PhysicsQueryView& queries, const Player& player, uint64_t self, Vec3 from,
                 Vec3 direction, float reach, float radius, uint64_t& outHit) {
    HIKARI::GameProjectPhysicsShapeCastQuery query{};
    query.shape.type = HIKARI::GameProjectPhysicsShapeType::Sphere;
    query.shape.radius = radius;
    query.startPosition = from;
    query.direction = direction;
    query.maxDistance = reach;
    query.filter.ignoredObjectHandle = self;
    query.filter.includeTriggers = 0;
    float travelled = 0.0f;
    for (int i = 0; i < kCollisionCastTries && query.maxDistance > kCollisionMinimumReach; ++i) {
        HIKARI::GameProjectPhysicsHit hit{};
        if (!queries.ShapeCast(query, hit) || !std::isfinite(hit.distance))
            return reach;
        travelled += std::clamp(hit.distance, 0.0f, query.maxDistance);
        if (!PassesThrough(player, self, hit.objectHandle)) {
            outHit = hit.objectHandle;
            return std::max(0.0f, travelled - kCollisionPadding);
        }
        query.startPosition = {from.x + direction.x * travelled, from.y + direction.y * travelled,
                               from.z + direction.z * travelled};
        query.maxDistance = reach - travelled;
        query.filter.ignoredObjectHandle = hit.objectHandle;
    }
    return reach;
}

// 縮める長さを、当たりから決まる長さ wanted へならす。縮める（近づく）時は cameraCollisionInSeconds で速く、戻る時は
// cameraCollisionReturnSeconds でゆっくり。ならしの間も、当たった所より球の半径の kCollisionDeepShare 分より奥へは
// 行かせない。当たりが無くなって十分戻ったら、ちょうど 0 にする。full は縮める前の長さ（縮める長さの上限）。
float StepCut(const Player& player, float cut, float& velocity, float wanted, float full, float dt) {
    const float seconds = wanted > cut ? player.cameraCollisionInSeconds : player.cameraCollisionReturnSeconds;
    cut = SmoothDamp(cut, wanted, velocity, seconds, kNoSpeedLimit, dt);
    const float deepest = wanted - player.cameraCollisionRadius * kCollisionDeepShare;
    if (cut < deepest) {
        cut = deepest;
        velocity = std::max(velocity, 0.0f);
    }
    if (cut <= 0.0f || (wanted <= 0.0f && cut < kCollisionSettleMeters)) {
        velocity = 0.0f;
        return 0.0f;
    }
    return std::min(cut, full);
}

} // namespace

// 体の上の軸 base から、ずらした軸 axis（肩越し・ロックの上げ）へ、そこから視点の向き back（単位ベクトル）へ distance、
// 半径 cameraCollisionRadius の球を投げ、当たったら手前で止める。軸のずらしを先に確かめるのは、壁に肩を付けて立った時、
// ずらした軸が壁の中に入り、そこから投げると当たりが分からないため。視点への球は、当たりで決まる（ならす前の）軸から
// 投げる（ならしの途中の軸は面に近すぎ、球が初めから面に重なって、距離が 0 に落ちるため）。縮めるのは長さだけ（ずらしの
// 割合と、軸から視点までの距離）で、見る向きは変えない。縮める長さが 0 の間は、axis も距離も前と同じ値のまま。
// axis を縮めた所へ動かし、軸から視点までの距離を返す。
float AvoidWalls(HIKARI::WorldView& world, uint64_t self, Player& player, Vec3 base, Vec3 back, float distance,
                 float dt, Vec3& axis) {
    player.cameraCollisionHit = 0u;
    const float radius = player.cameraCollisionRadius;
    if (radius <= 0.0f) {
        player.cameraCollisionOffsetCut = player.cameraCollisionOffsetVelocity = 0.0f;
        player.cameraCollisionCut = player.cameraCollisionVelocity = 0.0f;
        player.cameraCollisionMicros = 0.0f;
        return distance;
    }
    const auto started = std::chrono::steady_clock::now();
    const HIKARI::PhysicsQueryView queries = world.GetPhysicsQueries();
    const Vec3 offset{axis.x - base.x, axis.y - base.y, axis.z - base.z};
    const float offsetLength = std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
    float offsetSafe = offsetLength;
    Vec3 safeAxis = axis;
    if (offsetLength > kCollisionMinimumReach) {
        const Vec3 along{offset.x / offsetLength, offset.y / offsetLength, offset.z / offsetLength};
        offsetSafe = CastCamera(queries, player, self, base, along, offsetLength, radius, player.cameraCollisionHit);
        if (offsetSafe < offsetLength)
            safeAxis = {base.x + along.x * offsetSafe, base.y + along.y * offsetSafe, base.z + along.z * offsetSafe};
    }
    player.cameraCollisionOffsetCut =
        StepCut(player, player.cameraCollisionOffsetCut, player.cameraCollisionOffsetVelocity,
                offsetLength - offsetSafe, offsetLength, dt);
    float safe = distance;
    if (distance > kCollisionMinimumReach)
        safe = CastCamera(queries, player, self, safeAxis, back, distance, radius, player.cameraCollisionHit);
    player.cameraCollisionCut =
        StepCut(player, player.cameraCollisionCut, player.cameraCollisionVelocity, distance - safe, distance, dt);
    float used = player.cameraCollisionCut > 0.0f ? distance - player.cameraCollisionCut : distance;
    float share =
        player.cameraCollisionOffsetCut > 0.0f ? (offsetLength - player.cameraCollisionOffsetCut) / offsetLength : 1.0f;
    // 距離を縮めた割合で、軸のずらしも体へ寄せる（cameraCollisionPullAxis）。寄せた軸から視点の間は、まだ球を通して
    // いないので確かめ直し、当たればそこで止める（ならさない。潜らない方を先にする）。寄せた軸が、ずらしへ投げた球が
    // 触れずに通った所（当たりの手前）にある時だけ確かめる（それより先は面に近く、球が初めから重なって距離が 0
    // に落ちる）。
    if (player.cameraCollisionPullAxis && player.cameraCollisionCut > 0.0f && offsetLength > kCollisionMinimumReach) {
        const float pulled = used / distance;
        if (pulled < share) {
            share = pulled;
            const Vec3 pulledAxis{base.x + offset.x * share, base.y + offset.y * share, base.z + offset.z * share};
            if (share * offsetLength <= offsetSafe && used > kCollisionMinimumReach)
                used = std::min(
                    used, CastCamera(queries, player, self, pulledAxis, back, used, radius, player.cameraCollisionHit));
        }
    }
    if (share < 1.0f)
        axis = {base.x + offset.x * share, base.y + offset.y * share, base.z + offset.z * share};
    if (player.cameraTrace)
        player.cameraCollisionMicros =
            std::chrono::duration<float, std::micro>(std::chrono::steady_clock::now() - started).count();
    return used;
}

} // namespace Project_TD2_2::PlayerCameraDetail
