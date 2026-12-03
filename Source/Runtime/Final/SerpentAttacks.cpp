#include "SerpentAttacks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdRules.h"
#include "../Player/PlayerRules.h"
#include "SerpentMotion.h"

namespace Project_TD2_2::SerpentAttacks {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Add;
using VectorMath::Difference;
using VectorMath::Length;
using VectorMath::Scale;

enum class Kind { None = 0, Bolt = 1, Mist = 2 };

// 雷が出る体の所：頭からこの長さより後ろ、体の長さのこの割合より前。
constexpr float kBoltMinArc = 6.0f;
constexpr float kBoltMaxShare = 0.85f;
constexpr float kTiny = 1e-4f;

float Random01(SerpentAttackRuntime& attack) {
    uint32_t& s = attack.random;
    if (s == 0u)
        s = 1u;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s >> 8) * (1.0f / 16777216.0f);
}

void Log(const char* what, uint64_t tick, uint32_t serial, Vec3 at, const char* extra) {
    GameLog::InfoBounded<320>("Serpent", "%s tick=%llu serial=%u at=(%.2f,%.2f,%.2f) %s", what,
                              static_cast<unsigned long long>(tick), serial, static_cast<double>(at.x),
                              static_cast<double>(at.y), static_cast<double>(at.z), extra);
}

// 当たった：乗っていれば雲の上のまま HP を減らし、乗っていなければのけぞる。雲を少し遅くする。当たりが通ったか。
bool HitPlayer(Serpent& serpent, SerpentPlayerView& view, float damage, Vec3 from, float slowSeconds, float slowScale) {
    if (view.player == nullptr)
        return false;
    const bool applied = view.riding ? PlayerRules::ApplyRideDamage(*view.player, damage)
                                     : PlayerRules::ApplyDamage(*view.player, damage, Difference(view.center, from),
                                                                PlayerDamageKind::Stagger);
    if (!applied)
        return false;
    SerpentAttackRuntime& attack = serpent.attack;
    attack.slowScale = attack.slowLeft > 0.0f ? std::min(attack.slowScale, slowScale) : slowScale;
    attack.slowLeft = std::max(attack.slowLeft, slowSeconds);
    return true;
}

// ---- 雷 ----

bool BoltCharging(const SerpentState& state) {
    return std::any_of(std::begin(state.bolts), std::end(state.bolts),
                       [](const SerpentBolt& bolt) { return bolt.phase == SerpentBoltPhase::Charge; });
}

void StartBolts(Serpent& serpent, const SerpentPlayerView& view, int count, uint64_t tick) {
    SerpentState& state = serpent.state;
    SerpentAttackRuntime& attack = serpent.attack;
    int started = 0;
    for (size_t slot = 0; slot < kSerpentBoltCapacity && started < count; ++slot) {
        SerpentBolt& bolt = state.bolts[slot];
        if (bolt.phase != SerpentBoltPhase::None)
            continue;
        const float gap = static_cast<float>(started) * serpent.boltTripleGapSeconds;
        bolt = {};
        bolt.phase = SerpentBoltPhase::Charge;
        bolt.phaseLength = serpent.boltChargeSeconds + gap;
        // 落ちる所：プレイヤーがまっすぐ飛び続けた時に、落ちる時刻にいる所。
        bolt.target = Add(view.center, Scale(view.velocity, serpent.boltLeadSeconds + gap));
        bolt.radius = serpent.boltRadius;
        bolt.serial = ++attack.serial;
        const float longest = std::max(kBoltMinArc, state.bodyLength * kBoltMaxShare);
        attack.boltArc[slot] = std::clamp(SerpentMotion::BodyNearestArc(state, bolt.target), kBoltMinArc, longest);
        bolt.origin = SerpentMotion::BodyPoint(state, attack.boltArc[slot]);
        ++attack.boltsFired;
        ++started;
        char extra[160]{};
        std::snprintf(extra, sizeof(extra), "strikeIn=%.3f arc=%.2f player=(%.2f,%.2f,%.2f)",
                      static_cast<double>(bolt.phaseLength), static_cast<double>(attack.boltArc[slot]),
                      static_cast<double>(view.center.x), static_cast<double>(view.center.y),
                      static_cast<double>(view.center.z));
        Log("BoltCharge", tick, bolt.serial, bolt.target, extra);
    }
}

// 落ちた tick の当たり（1 度だけ）：プレイヤーの体の中心が、落ちる所から半径の中にいれば当たり。
void Strike(Serpent& serpent, SerpentBolt& bolt, SerpentPlayerView& view, uint64_t tick) {
    const float miss = view.player != nullptr ? Length(Difference(view.center, bolt.target)) : -1.0f;
    bolt.hit = view.player != nullptr && miss <= bolt.radius &&
               HitPlayer(serpent, view, serpent.boltDamage, bolt.origin, serpent.boltHitSlowSeconds,
                         serpent.boltHitSpeedScale);
    if (bolt.hit)
        ++serpent.attack.boltsHit;
    char extra[160]{};
    std::snprintf(extra, sizeof(extra), "hit=%d miss=%.2f radius=%.2f health=%.2f", static_cast<int>(bolt.hit),
                  static_cast<double>(miss), static_cast<double>(bolt.radius),
                  static_cast<double>(view.player != nullptr ? PlayerRules::GetHealth(*view.player) : -1.0f));
    Log("BoltStrike", tick, bolt.serial, bolt.target, extra);
}

void StepBolts(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentState& state = serpent.state;
    for (size_t slot = 0; slot < kSerpentBoltCapacity; ++slot) {
        SerpentBolt& bolt = state.bolts[slot];
        if (bolt.phase == SerpentBoltPhase::None)
            continue;
        bolt.phaseSeconds += dt;
        switch (bolt.phase) {
        case SerpentBoltPhase::Charge:
            // 予兆の間、出る所は体の同じ所に付いて動く。
            bolt.origin = SerpentMotion::BodyPoint(state, serpent.attack.boltArc[slot]);
            if (bolt.phaseSeconds + kTiny < bolt.phaseLength)
                break;
            bolt.phase = SerpentBoltPhase::Strike;
            bolt.phaseSeconds = 0.0f;
            bolt.phaseLength = std::max(serpent.boltStrikeSeconds, dt);
            Strike(serpent, bolt, view, tick);
            break;
        case SerpentBoltPhase::Strike:
            if (bolt.phaseSeconds + kTiny < bolt.phaseLength)
                break;
            bolt.phase = SerpentBoltPhase::Fade;
            bolt.phaseSeconds = 0.0f;
            bolt.phaseLength = serpent.boltFadeSeconds;
            if (bolt.phaseLength <= 0.0f)
                bolt = {};
            break;
        case SerpentBoltPhase::Fade:
            if (bolt.phaseSeconds + kTiny >= bolt.phaseLength)
                bolt = {};
            break;
        default: break;
        }
    }
}

// 溜めの光：予兆の雷のうち一番進んだもの（溜め切ったら 1 のまま）。予兆が無くなったら下げて 0 へ。
void StepCharge(Serpent& serpent, float dt) {
    SerpentAttackRuntime& attack = serpent.attack;
    float charging = -1.0f;
    for (const SerpentBolt& bolt : serpent.state.bolts) {
        if (bolt.phase == SerpentBoltPhase::Charge)
            charging =
                std::max(charging, VectorMath::Clamp01(bolt.phaseSeconds / std::max(serpent.boltChargeSeconds, kTiny)));
    }
    if (charging >= 0.0f)
        attack.chargeLevel = charging;
    else
        attack.chargeLevel = serpent.boltChargeFallSeconds > 0.0f
                                 ? std::max(0.0f, attack.chargeLevel - dt / serpent.boltChargeFallSeconds)
                                 : 0.0f;
    serpent.state.charge = attack.chargeLevel;
}

// ---- 霧の塊 ----

size_t FreeMists(const SerpentState& state) {
    return static_cast<size_t>(std::count_if(std::begin(state.mists), std::end(state.mists),
                                             [](const SerpentMist& m) { return m.phase == SerpentMistPhase::None; }));
}

// 吐く体の所：プレイヤーにいちばん近い所。それが近すぎる（プレイヤーが体に触れている）時は、頭の方へずらした所。
Vec3 MistBodyPoint(const Serpent& serpent, Vec3 player) {
    const SerpentState& state = serpent.state;
    constexpr float kStep = 2.0f;
    float arc = SerpentMotion::BodyNearestArc(state, player);
    Vec3 body = SerpentMotion::BodyPoint(state, arc);
    while (arc > 0.0f && Length(Difference(body, player)) < serpent.mistMinSpawnDistance) {
        arc = std::max(0.0f, arc - kStep);
        body = SerpentMotion::BodyPoint(state, arc);
    }
    return body;
}

void StartMists(Serpent& serpent, const SerpentPlayerView& view, uint64_t tick) {
    SerpentState& state = serpent.state;
    SerpentAttackRuntime& attack = serpent.attack;
    const int low = std::max(1, std::min(serpent.mistCountMin, serpent.mistCountMax));
    const int high = std::max(low, std::max(serpent.mistCountMin, serpent.mistCountMax));
    const int wanted =
        low + std::min(high - low, static_cast<int>(Random01(attack) * static_cast<float>(high - low + 1)));
    const int count = std::min(wanted, static_cast<int>(FreeMists(state)));
    // 吐く所：体の、プレイヤーに近い所の、プレイヤーの側の表。
    const Vec3 body = MistBodyPoint(serpent, view.center);
    const Vec3 toPlayer = VectorMath::Normalize(Difference(view.center, body), state.headForward);
    const Vec3 mouth = Add(body, Scale(toPlayer, state.bodyRadius + serpent.mistRadius));
    const Vec3 travel = VectorMath::Normalize({view.velocity.x, 0.0f, view.velocity.z}, {toPlayer.x, 0.0f, toPlayer.z});
    const Vec3 side = VectorMath::FlatLeft(travel);
    int made = 0;
    for (SerpentMist& mist : state.mists) {
        if (made >= count)
            break;
        if (mist.phase != SerpentMistPhase::None)
            continue;
        // まっすぐ飛び続けるプレイヤーと、meet 秒後に横へずらした所で出会う速度（プレイヤーより遅く漂う）。
        const float meet =
            std::max(0.1f, serpent.mistMeetSeconds + static_cast<float>(made) * serpent.mistMeetStepSeconds);
        const float offset =
            (static_cast<float>(made) - 0.5f * static_cast<float>(count - 1)) * serpent.mistSpreadMeters;
        const Vec3 meetAt = Add(Add(view.center, Scale(view.velocity, meet)), Scale(side, offset));
        mist = {};
        mist.phase = SerpentMistPhase::Fly;
        mist.position = Add(mouth, Scale(side, offset * 0.25f));
        mist.velocity = Scale(Difference(meetAt, mist.position), 1.0f / meet);
        mist.radius = serpent.mistRadius;
        mist.serial = ++attack.serial;
        ++attack.mistsSpawned;
        ++made;
        char extra[160]{};
        std::snprintf(extra, sizeof(extra), "meet=%.2f speed=%.2f count=%d", static_cast<double>(meet),
                      static_cast<double>(Length(mist.velocity)), count);
        Log("MistSpawn", tick, mist.serial, mist.position, extra);
    }
}

// 吸い込みの扇の中か：口からの距離が届き、口の向きからの方角（水平）が扇の片側の角度より小さい。高さの差は問わない
// （塊は上や下から来る。口は地面の霧を吸うために下を向いているので、立体の角度で測ると上から来る塊を捕まえられない）。
// 真上・真下（水平の距離が mistCatchOverheadMeters より短い）は方角が決まらないので、入っている扱いにする。
bool InFan(const Serpent& serpent, const Gourd& gourd, Vec3 position) {
    const Vec3 to = Difference(position, GourdRules::GetMouthPosition(gourd));
    if (Length(to) > serpent.mistCatchRange)
        return false;
    const Vec3 flatTo{to.x, 0.0f, to.z};
    const Vec3 flatAim{gourd.aimDirection.x, 0.0f, gourd.aimDirection.z};
    const float reach = Length(flatTo);
    const float aim = Length(flatAim);
    if (reach <= std::max(serpent.mistCatchOverheadMeters, kTiny) || aim <= kTiny)
        return true;
    const float cosine = VectorMath::Dot(flatTo, flatAim) / (reach * aim);
    return cosine >= std::cos(serpent.mistCatchFanDegrees * VectorMath::kRadiansPerDegree);
}

void EnterMist(SerpentMist& mist, SerpentMistPhase phase) {
    mist.phase = phase;
    mist.phaseSeconds = 0.0f;
}

// 漂う塊の向きを、プレイヤーの先回りの所（今の所＋速度×届くまでの秒）へ、決まった角速度まで寄せる。速さは変えない。
void SteerMist(const Serpent& serpent, SerpentMist& mist, const SerpentPlayerView& view, float dt) {
    if (view.player == nullptr || serpent.mistHomingDegreesPerSecond <= 0.0f)
        return;
    const float speed = Length(mist.velocity);
    if (speed <= kTiny)
        return;
    const float reach = std::min(Length(Difference(view.center, mist.position)) / speed, serpent.mistMeetSeconds);
    const Vec3 aim = Add(view.center, Scale(view.velocity, reach));
    const Vec3 from = Scale(mist.velocity, 1.0f / speed);
    const Vec3 to = VectorMath::Normalize(Difference(aim, mist.position), from);
    const float angle = std::acos(std::clamp(VectorMath::Dot(from, to), -1.0f, 1.0f));
    const float turn = serpent.mistHomingDegreesPerSecond * VectorMath::kRadiansPerDegree * dt;
    const Vec3 direction = angle <= turn || angle <= kTiny ? to : VectorMath::TurnToward(from, to, turn / angle);
    mist.velocity = Scale(direction, speed);
}

// 漂う塊の 1 tick：吸い込みに捕まる・プレイヤーに当たって弾ける・寿命で薄れる。
void StepFlying(Serpent& serpent, SerpentMist& mist, SerpentPlayerView& view, float& room, uint64_t tick) {
    SerpentAttackRuntime& attack = serpent.attack;
    if (view.gourd != nullptr && GourdRules::IsAbsorbing(*view.gourd) && GourdRules::IsRoomLeft(room) &&
        InFan(serpent, *view.gourd, mist.position)) {
        EnterMist(mist, SerpentMistPhase::Pulled);
        mist.pull = 0.0f;
        mist.pullFrom = mist.position;
        room -= serpent.mistSmoke;
        Log("MistPulled", tick, mist.serial, mist.position, "");
        return;
    }
    if (view.player != nullptr &&
        Length(Difference(view.center, mist.position)) <= mist.radius + serpent.mistPlayerRadius) {
        const bool hit = HitPlayer(serpent, view, serpent.mistDamage, mist.position, serpent.mistHitSlowSeconds,
                                   serpent.mistHitSpeedScale);
        EnterMist(mist, SerpentMistPhase::Burst);
        mist.velocity = Scale(view.velocity, 0.3f);
        ++attack.mistsBurst;
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "hit=%d health=%.2f", static_cast<int>(hit),
                      static_cast<double>(PlayerRules::GetHealth(*view.player)));
        Log("MistBurst", tick, mist.serial, mist.position, extra);
        return;
    }
    if (mist.phaseSeconds >= serpent.mistLifeSeconds) {
        EnterMist(mist, SerpentMistPhase::Fade);
        ++attack.mistsFaded;
        Log("MistFade", tick, mist.serial, mist.position, "");
    }
}

// 引き込まれる塊の 1 tick：引き込み始めの所から、ひょうたんの口へ。入りきったら霧を足す。
void StepPulled(Serpent& serpent, SerpentMist& mist, SerpentPlayerView& view, float dt, uint64_t tick) {
    if (view.gourd == nullptr) {
        EnterMist(mist, SerpentMistPhase::Fade);
        return;
    }
    Gourd& gourd = *view.gourd;
    mist.pull = VectorMath::Clamp01(mist.phaseSeconds / std::max(serpent.mistPullSeconds, kTiny));
    const Vec3 before = mist.position;
    mist.position =
        VectorMath::Lerp(mist.pullFrom, GourdRules::GetMouthPosition(gourd), VectorMath::Smoothstep(mist.pull));
    mist.velocity = dt > 0.0f ? Scale(Difference(mist.position, before), 1.0f / dt) : Vec3{};
    GourdRules::NotifySwallowing(gourd);
    GourdRules::NotePull(gourd, mist.pull);
    if (mist.pull < 1.0f)
        return;
    const float added = GourdRules::AddSmoke(gourd, serpent.mistSmoke);
    GourdRules::NotifyCatch(gourd, 1, false, false);
    EnterMist(mist, SerpentMistPhase::Absorbed);
    ++serpent.attack.mistsAbsorbed;
    char extra[96]{};
    std::snprintf(extra, sizeof(extra), "added=%.2f smoke=%.2f", static_cast<double>(added),
                  static_cast<double>(GourdRules::GetSmoke(gourd)));
    Log("MistAbsorbed", tick, mist.serial, mist.position, extra);
}

void StepMists(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentState& state = serpent.state;
    // 吸い込みがあと取り込める量（引き込み中の塊が入りきった時に足す分を先に引く）。
    float room = view.gourd != nullptr ? GourdRules::GetCatchRoom(*view.gourd) : 0.0f;
    for (const SerpentMist& mist : state.mists) {
        if (mist.phase == SerpentMistPhase::Pulled)
            room -= serpent.mistSmoke;
    }
    for (SerpentMist& mist : state.mists) {
        if (mist.phase == SerpentMistPhase::None)
            continue;
        // 入りきった塊は、その tick だけ見せて消す。
        if (mist.phase == SerpentMistPhase::Absorbed) {
            mist = {};
            continue;
        }
        mist.phaseSeconds += dt;
        switch (mist.phase) {
        case SerpentMistPhase::Fly:
            SteerMist(serpent, mist, view, dt);
            mist.position = Add(mist.position, Scale(mist.velocity, dt));
            StepFlying(serpent, mist, view, room, tick);
            break;
        case SerpentMistPhase::Pulled: StepPulled(serpent, mist, view, dt, tick); break;
        case SerpentMistPhase::Burst:
        case SerpentMistPhase::Fade: {
            mist.position = Add(mist.position, Scale(mist.velocity, dt));
            const float hold =
                mist.phase == SerpentMistPhase::Burst ? serpent.mistBurstSeconds : serpent.mistFadeSeconds;
            if (mist.phaseSeconds >= hold)
                mist = {};
            break;
        }
        default: break;
        }
    }
}

// ---- 選び方 ----

// 次の攻撃：確かめ用の指定 → 霧が少なければ霧 → 前と違う方（交互の強さ）→ 雷の割合。
Kind Choose(Serpent& serpent, const SerpentPlayerView& view) {
    SerpentAttackRuntime& attack = serpent.attack;
    if (serpent.testAttack == "Mist")
        return Kind::Mist;
    if (serpent.testAttack == "Bolt" || serpent.testAttack == "Bolt3")
        return Kind::Bolt;
    if (view.gourd != nullptr) {
        const float capacity = GourdRules::GetCapacity(*view.gourd);
        if (capacity > 0.0f && GourdRules::GetSmoke(*view.gourd) < serpent.attackMistGuaranteeFraction * capacity)
            return Kind::Mist;
    }
    const Kind last = static_cast<Kind>(attack.lastKind);
    if (last != Kind::None && Random01(attack) < serpent.attackAlternateChance)
        return last == Kind::Bolt ? Kind::Mist : Kind::Bolt;
    return Random01(attack) < serpent.attackBoltWeight ? Kind::Bolt : Kind::Mist;
}

int BoltCount(Serpent& serpent) {
    if (serpent.testAttack == "Bolt3")
        return 3;
    if (serpent.testAttack == "Bolt")
        return 1;
    return Random01(serpent.attack) < serpent.boltTripleChance ? 3 : 1;
}

void Schedule(Serpent& serpent, float delay) {
    serpent.attack.nextSeconds = serpent.chase.seconds + std::max(0.0f, delay);
    serpent.attack.scheduled = true;
}

void Launch(Serpent& serpent, const SerpentPlayerView& view, uint64_t tick) {
    SerpentAttackRuntime& attack = serpent.attack;
    Kind kind = Choose(serpent, view);
    if (kind == Kind::Mist && FreeMists(serpent.state) == 0)
        kind = Kind::Bolt;
    const int bolts = kind == Kind::Bolt ? BoltCount(serpent) : 0;
    // 攻撃の始めに吠える（見た目が頭の光と口の開きに使う）。
    serpent.state.roarSeconds = 0.0f;
    attack.lastKind = static_cast<int>(kind);
    GameLog::InfoBounded<200>("Serpent", "Attack tick=%llu kind=%s bolts=%d seconds=%.3f distance=%.2f smoke=%.2f",
                              static_cast<unsigned long long>(tick), kind == Kind::Bolt ? "Bolt" : "Mist", bolts,
                              static_cast<double>(serpent.chase.seconds), static_cast<double>(serpent.chase.distance),
                              static_cast<double>(view.gourd != nullptr ? GourdRules::GetSmoke(*view.gourd) : -1.0f));
    if (kind == Kind::Bolt)
        StartBolts(serpent, view, bolts, tick);
    else
        StartMists(serpent, view, tick);
}

} // namespace

void Reset(Serpent& serpent) {
    serpent.attack = {};
    serpent.attack.random = static_cast<uint32_t>(std::max(1, serpent.attackSeed));
    for (SerpentBolt& bolt : serpent.state.bolts)
        bolt = {};
    for (SerpentMist& mist : serpent.state.mists)
        mist = {};
    serpent.state.charge = 0.0f;
}

void Step(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentAttackRuntime& attack = serpent.attack;
    if (!attack.scheduled)
        Schedule(serpent, serpent.chaseFirstAttackSeconds);
    StepBolts(serpent, view, dt, tick);
    StepMists(serpent, view, dt, tick);
    StepCharge(serpent, dt);
    // 乗って追って来ていて、近く、予兆の雷が無い時だけ出す（来ていなければ間合いが来たまま待つ）。
    const bool ready = view.player != nullptr && view.riding && serpent.chase.distance >= 0.0f &&
                       serpent.chase.distance <= serpent.attackMaxDistance && !BoltCharging(serpent.state);
    if (serpent.chase.seconds < attack.nextSeconds || !ready)
        return;
    Launch(serpent, view, tick);
    const float low = std::min(serpent.attackIntervalMin, serpent.attackIntervalMax);
    const float high = std::max(serpent.attackIntervalMin, serpent.attackIntervalMax);
    Schedule(serpent, VectorMath::Lerp(low, high, Random01(attack)));
    // 確かめ用の数を 1 行で残す（攻撃のたび）。
    GameLog::InfoBounded<200>("Serpent",
                              "AttackCount tick=%llu boltsFired=%d boltsHit=%d mists=%d absorbed=%d burst=%d faded=%d "
                              "next=%.3f",
                              static_cast<unsigned long long>(tick), attack.boltsFired, attack.boltsHit,
                              attack.mistsSpawned, attack.mistsAbsorbed, attack.mistsBurst, attack.mistsFaded,
                              static_cast<double>(attack.nextSeconds));
}

} // namespace Project_TD2_2::SerpentAttacks
