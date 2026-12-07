#include <algorithm>
#include <array>
#include <cmath>

#include "../Common/VectorMath.h"
#include "FinalPhaseComponent.h"
#include "FinalPhaseRules.h"
#include "SerpentBodyShape.h"
#include "SerpentHash.h"

namespace Project_TD2_2 {
namespace {

using SerpentHash::Mix;
using SerpentHash::Unit;
using VectorMath::Add;
using VectorMath::Clamp01;
using VectorMath::Cross;
using VectorMath::Difference;
using VectorMath::Dot;
using VectorMath::Lerp;
using VectorMath::Normalize;
using VectorMath::Scale;
using VectorMath::Vec3;

constexpr float kPi = 3.14159265f;

// 最後の一発：当たる拍が資産に無い時の飛ぶ長さと、当たった後に筋が縮んで消える長さ（秒）。筋の点の数。
constexpr float kTracerFallbackSeconds = 0.12f;
constexpr float kTracerLingerSeconds = 0.09f;
constexpr size_t kTracerPoints = 6;
// 筋の尾の幅と明るさ（頭に対する割合）。
constexpr float kTracerTailWidth = 0.2f;
constexpr float kTracerTailLight = 0.08f;

// 雲のしぶき：同時に出す塊の数（煙の管の枠）。雲海を破ったと見る窓（頭が雲海の面からこれより上なら、跳んで来たと見て
// 出さない。m）と、上向きの速さの下限（向きの上の成分）。
constexpr uint32_t kSplashPuffs = 6u;
constexpr float kBreachWindow = 40.0f;
constexpr float kBreachUpward = 0.3f;
// 破った瞬間の柱（体に引かれて高く噴き上がる雲）：塊の数、出始めのずれ（秒）、半径の倍率、真上からの傾き（度）、
// 落ちて来る長さ（噴き上がる長さに対する割合）、尾の長さ（半径に対する倍率）。
constexpr uint32_t kCrownPuffs = 4u;
constexpr float kCrownJitter = 0.14f;
constexpr float kCrownRadius = 1.6f;
constexpr float kCrownTiltMin = 9.0f;
constexpr float kCrownTiltMax = 24.0f;
constexpr float kCrownSag = 0.2f;
constexpr float kCrownTrail = 5.0f;
// 根元で湧き続ける塊：真上からの傾き（度）、落ちて来る長さ、尾の長さ。
constexpr float kSplashTiltMin = 22.0f;
constexpr float kSplashTiltMax = 60.0f;
constexpr float kSplashSag = 0.4f;
constexpr float kSplashTrail = 3.6f;
// 塊の太さ（始め〜終わり。半径に対する倍率）、現れる長さと薄れ始める所（寿命に対する割合）、進むにつれて外へ倒れる割合。
constexpr float kSplashSwellFrom = 0.45f;
constexpr float kSplashSwellTo = 1.5f;
constexpr float kSplashAppear = 0.07f;
constexpr float kSplashFadeFrom = 0.5f;
constexpr float kSplashLean = 0.3f;
// 体が雲海を抜けていると見る高さの余裕（体の半径に対する倍率）。
constexpr float kSplashFeedMargin = 1.5f;

// 体から走る放電・吠えた時の雷：光る長さ（落ちた瞬間・残る光。秒）。
constexpr float kArcStrikeSeconds = 0.07f;
constexpr float kArcFadeSeconds = 0.38f;
constexpr float kRoarStrikeSeconds = 0.1f;
constexpr float kRoarFadeSeconds = 0.55f;
// 放電が出る所：頭からの長さの上限 (m) と、体の表（半径に対する倍率）。出始めのずれ（間隔に対する割合）。
constexpr float kArcSpan = 64.0f;
constexpr float kArcSurface = 0.75f;
constexpr float kArcJitter = 0.45f;
// 放電の先で弾ける大きさ (m)。
constexpr float kArcBurstRadius = 1.8f;
// 吠えた時の雷：1 本ごとの遅れ（秒）、出る所の頭からの長さ（始めと、1 本ごとに足す分。m）、下への寄せ、先で弾ける大きさ (m)。
constexpr float kRoarStagger = 0.06f;
constexpr float kRoarArcFrom = 14.0f;
constexpr float kRoarArcStep = 10.0f;
constexpr float kRoarDownBias = 0.55f;
constexpr float kRoarBurstRadius = 4.0f;
// 番号の土台（雷の形の種。規則の雷の番号と重ならないよう大きくする）。
constexpr uint32_t kArcSerialBase = 0x40000000u;
constexpr uint32_t kRoarSerialBase = 0x50000000u;
constexpr uint32_t kShowBoltSerialBase = 0x51000000u;
constexpr uint32_t kAbsorbBoltSerialBase = 0x52000000u;
// 吸い込みの雷：残る光の長さ（秒。吠えた時より長く、口の中へ消えて行くように）。
constexpr float kAbsorbFadeSeconds = 0.7f;
// 種の土台（吠えた時と拍 Final.Bolt で、雷の向きと形を変える）。
constexpr uint32_t kRoarSeedBase = 71u;
constexpr uint32_t kShowBoltSeedBase = 131u;
constexpr uint32_t kAbsorbBoltSeedBase = 211u;

// 体の上の、頭から arc m の所（背骨の点の間は直線）と、そこの尾へ向かう向き。
void BodyPoint(const SerpentState& serpent, float arc, Vec3& point, Vec3& tangent) {
    point = serpent.headPosition;
    tangent = Scale(serpent.headForward, -1.0f);
    if (serpent.spineCount < 2 || serpent.bodyLength <= 0.0f)
        return;
    const float spacing = serpent.bodyLength / static_cast<float>(serpent.spineCount - 1);
    const float at = std::clamp(arc / std::max(spacing, 0.01f), 0.0f, static_cast<float>(serpent.spineCount - 1) - 0.001f);
    const size_t index = static_cast<size_t>(at);
    const Vec3 from = serpent.spine[index].position;
    const Vec3 to = serpent.spine[index + 1].position;
    point = Lerp(from, to, at - static_cast<float>(index));
    tangent = Normalize(Difference(to, from), tangent);
}

// axis に直角な、種から決まる単位の向き。
Vec3 Around(Vec3 axis, uint32_t seed) {
    const Vec3 random = SerpentHash::Direction(seed);
    return Normalize(Difference(random, Scale(axis, Dot(random, axis))),
                     Cross(axis, std::fabs(axis.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f}));
}

// 最後の一発：ひょうたんの口からボスの胸へ走る光の筋。撃った時から当たるまで頭が進み、後ろへ尾を引く。当たった後は
// 尾が当たった所へ縮んで消える。
void AddTracer(const FinalPhase& final, const SerpentLook& look, SerpentBodyFrame& out) {
    const FinalPhaseState& state = final.state;
    if (!state.shotFired || state.skipped || state.shotSeconds < 0.0f || look.showTracerIntensity <= 0.0f)
        return;
    const FinalCueTime& impact = FinalPhaseRules::Cue(final, FinalCue::Impact);
    const float flight = impact.start > state.shotSeconds ? impact.start - state.shotSeconds : kTracerFallbackSeconds;
    const float since = state.showSeconds - state.shotSeconds;
    if (since < 0.0f || since > flight + kTracerLingerSeconds)
        return;
    const float head = Clamp01(since / flight);
    const float after = Clamp01((since - flight) / kTracerLingerSeconds);
    const float tail = Lerp(std::max(head - look.showTracerLength, 0.0f), head, after);
    if (head - tail < 0.002f)
        return;
    std::array<Vec3, kTracerPoints> points{};
    for (size_t index = 0; index < kTracerPoints; ++index) {
        const float t = static_cast<float>(index) / static_cast<float>(kTracerPoints - 1);
        points[index] = Lerp(state.shotFrom, state.shotTo, Lerp(tail, head, t));
    }
    const float strength = look.showTracerIntensity * (1.0f - after);
    const Vec3 light{look.showTracerColor.r * strength, look.showTracerColor.g * strength, look.showTracerColor.b * strength};
    // 折れ線は尾から頭へ並べる：尾は細く暗く、頭は太く明るい。
    SerpentBoltShape::AddLine(points.data(), points.size(), look.showTracerWidth * kTracerTailWidth, look.showTracerWidth,
                              Scale(light, kTracerTailLight), 1.0f / kTracerTailLight, out);
}

// 決まった道筋をたどっている間の時計と、頭が雲海を破った時を覚える。
void Track(const SerpentState* serpent, SerpentLook& look, float dt) {
    SerpentLookState& state = look.state;
    if (serpent == nullptr || serpent->mode != SerpentMode::Scripted) {
        state.scriptSeconds = -1.0f;
        state.breachSeconds = -1.0f;
        return;
    }
    const float sea = look.lookSeaHeight;
    const bool below = serpent->headPosition.y < sea;
    if (state.scriptSeconds < 0.0f) {
        state.scriptSeconds = 0.0f;
        state.breachSeconds = -1.0f;
        state.breachFeedSeconds = 0.0f;
        state.headBelowSea = below;
        return;
    }
    const float step = std::max(dt, 0.0f);
    state.scriptSeconds += step;
    if (state.breachSeconds >= 0.0f) {
        state.breachSeconds += step;
        // 体がまだ雲海を抜けている間は、しぶきを出し続ける。
        const float margin = std::max(serpent->bodyRadius, 0.5f) * kSplashFeedMargin;
        for (size_t index = 0; index < serpent->spineCount; ++index) {
            if (serpent->spine[index].position.y < sea + margin) {
                state.breachFeedSeconds = state.breachSeconds;
                break;
            }
        }
    } else if (state.headBelowSea && !below && serpent->headForward.y > kBreachUpward &&
               serpent->headPosition.y < sea + kBreachWindow) {
        state.breachSeconds = 0.0f;
        state.breachFeedSeconds = 0.0f;
        state.breachOrigin = {serpent->headPosition.x, sea, serpent->headPosition.z};
    }
    state.headBelowSea = below;
}

// しぶきの塊の一巡り：生まれた時（破ってからの秒）、寿命、番号、破った瞬間の柱か。
struct SplashRound {
    float born = 0.0f;
    float life = 1.0f;
    uint32_t serial = 0u;
    bool crown = false;
};

// 枠 slot が、破ってから seconds 秒の時に出している塊。出していなければ false。始めの kCrownPuffs 個の枠は、まず破った
// 瞬間の柱を出し、それが消えてから根元で湧く塊の巡りに入る。残りの枠は始めから根元で湧く。
bool SplashAt(const SerpentLook& look, uint32_t slot, float seconds, SplashRound& out) {
    const float life = std::max(look.showSplashSeconds, 0.2f);
    float start = life * static_cast<float>(slot) / static_cast<float>(kSplashPuffs);
    if (slot < kCrownPuffs) {
        const float crownLife = std::max(look.showCrownSeconds, 0.2f);
        const float born = kCrownJitter * Unit(Mix(slot, 5u));
        if (seconds < born)
            return false;
        if (seconds < born + crownLife) {
            out = {born, crownLife, slot, true};
            return true;
        }
        start += born + crownLife;
    }
    if (seconds < start)
        return false;
    const float round = std::floor((seconds - start) / life);
    out = {start + round * life, life, (static_cast<uint32_t>(round) + 1u) * kSplashPuffs + slot, false};
    return true;
}

// 雲海を破る所の白い雲：破った瞬間は、体に引かれた雲が柱のまわりに高く噴き上がって落ちる。その後は、体が雲海を抜けて
// いる間、根元で上と外へ湧いて広がり、薄れる塊を、ずらして出し続ける。
void AddSplash(const SerpentState& serpent, const SerpentLook& look, SerpentBodyFrame& out) {
    const SerpentLookState& state = look.state;
    if (state.breachSeconds < 0.0f || look.showSplashDensity <= 0.0f)
        return;
    for (uint32_t slot = 0u; slot < kSplashPuffs; ++slot) {
        SplashRound round;
        if (!SplashAt(look, slot, state.breachSeconds, round))
            continue;
        // 体が雲海を抜けきった後に生まれるはずの塊は出さない。
        if (!round.crown && round.born > state.breachFeedSeconds + round.life / static_cast<float>(kSplashPuffs))
            continue;
        const float u = Clamp01((state.breachSeconds - round.born) / round.life);
        const uint32_t serial = round.serial;
        const float reach =
            (round.crown ? look.showCrownReach : look.showSplashReach) * Lerp(0.8f, 1.12f, Unit(Mix(serial, 21u)));
        const float sagAmount = round.crown ? kCrownSag : kSplashSag;
        // 向き：柱は 4 方へ、根元の塊は黄金角で回して並べ、真上から外へ傾ける。
        const float azimuth = round.crown ? (static_cast<float>(slot) + 0.5f * Unit(Mix(serial, 22u))) * 0.5f * kPi
                                          : static_cast<float>(serial) * 2.39996f + Unit(Mix(serial, 22u)) * 0.6f;
        const float tilt = (round.crown ? Lerp(kCrownTiltMin, kCrownTiltMax, Unit(Mix(serial, 23u)))
                                        : Lerp(kSplashTiltMin, kSplashTiltMax, Unit(Mix(serial, 23u)))) *
                           kPi / 180.0f;
        const Vec3 outward{std::cos(azimuth), 0.0f, std::sin(azimuth)};
        const Vec3 throwDirection = Add(Scale(outward, std::sin(tilt)), Vec3{0.0f, std::cos(tilt), 0.0f});
        // 噴き上がりは始めが速く、後は落ちて来る。
        const float travel = reach * (1.0f - (1.0f - u) * (1.0f - u));
        const float sag = reach * sagAmount * u * u;
        const Vec3 start = Add(state.breachOrigin, Scale(outward, std::max(serpent.bodyRadius, 0.5f)));
        SerpentPuff puff{};
        puff.position = Add(Add(start, Scale(throwDirection, travel)), Vec3{0.0f, -sag, 0.0f});
        // 頭は噴き上がった向きのまま（落ち始めても裏返さない：尾は根元へつながる柱に見える）。少しずつ外へ倒れる。
        puff.direction = Normalize(Lerp(throwDirection, outward, kSplashLean * u), throwDirection);
        puff.radius = look.showSplashRadius * (round.crown ? kCrownRadius : 1.0f) *
                      Lerp(kSplashSwellFrom, kSplashSwellTo, std::sqrt(u));
        puff.trail = round.crown ? kCrownTrail : kSplashTrail;
        const float fade = Clamp01((u - kSplashFadeFrom) / (1.0f - kSplashFadeFrom));
        puff.presence = Clamp01(u / kSplashAppear) * (1.0f - fade * fade * (3.0f - 2.0f * fade));
        puff.color = look.showSplashColor;
        puff.density = look.showSplashDensity;
        puff.lightScale = look.showSplashLight;
        puff.serial = serial + 1000u;
        SerpentMistShape::AddPuff(puff, look, out);
    }
}

// 光る長さの中の段階を入れる。光っていなければ false。
bool SetPhase(SerpentBolt& bolt, float local, float strikeSeconds, float fadeSeconds) {
    if (local < 0.0f || local >= strikeSeconds + fadeSeconds)
        return false;
    if (local < strikeSeconds) {
        bolt.phase = SerpentBoltPhase::Strike;
        bolt.phaseSeconds = local;
        bolt.phaseLength = strikeSeconds;
    } else {
        bolt.phase = SerpentBoltPhase::Fade;
        bolt.phaseSeconds = local - strikeSeconds;
        bolt.phaseLength = fadeSeconds;
    }
    return true;
}

// 回っている間に体から走る放電：間隔ごとに 1 本、体の表から外へ短く走って消える（体と一緒に動く）。
void AddArcs(const SerpentState& serpent, const SerpentLook& look, SerpentBodyFrame& out) {
    const SerpentLookState& state = look.state;
    const float period = look.showArcPeriod;
    if (period <= 0.0f || state.scriptSeconds < 0.0f || state.breachSeconds < 0.0f)
        return;
    const float sea = look.lookSeaHeight + look.lookSeaFade;
    const int current = static_cast<int>(std::floor(state.scriptSeconds / period));
    for (int round = std::max(current - 1, 0); round <= current; ++round) {
        const uint32_t seed = static_cast<uint32_t>(round) + 17u;
        const float start = (static_cast<float>(round) + Unit(Mix(seed, 31u)) * kArcJitter) * period;
        SerpentBolt bolt{};
        if (!SetPhase(bolt, state.scriptSeconds - start, kArcStrikeSeconds, kArcFadeSeconds))
            continue;
        Vec3 point;
        Vec3 tangent;
        BodyPoint(serpent, Unit(Mix(seed, 32u)) * std::min(serpent.bodyLength, kArcSpan), point, tangent);
        // 雲海に隠れている所からは出さない。
        if (point.y < sea)
            continue;
        const Vec3 outward = Around(tangent, Mix(seed, 33u));
        const Vec3 away = Normalize(Add(outward, Scale(SerpentHash::Direction(Mix(seed, 34u)), 0.45f)), outward);
        bolt.origin = Add(point, Scale(outward, serpent.bodyRadius * kArcSurface));
        bolt.target = Add(bolt.origin, Scale(away, look.showArcReach * Lerp(0.6f, 1.2f, Unit(Mix(seed, 35u)))));
        bolt.radius = kArcBurstRadius;
        bolt.serial = kArcSerialBase + seed;
        SerpentBoltShape::Add(bolt, look, look.showArcGain, out);
    }
}

// 落ちている雷を、落ちた瞬間の効果を出す並びへ入れる。
void Register(SerpentLook& look, const SerpentBolt& bolt, float gain) {
    SerpentLookState& state = look.state;
    if (bolt.phase != SerpentBoltPhase::Strike || state.showStrikeCount >= state.showStrikes.size())
        return;
    state.showStrikes[state.showStrikeCount] = bolt;
    state.showStrikeGains[state.showStrikeCount] = gain;
    ++state.showStrikeCount;
}

// 体から落ちる雷のひとまとまり（吠えた時・拍 Final.Bolt）。
struct BoltBurst {
    float seconds = -1.0f; // 落とし始めてからの秒（負は出さない）
    int count = 0;
    float reach = 0.0f;
    float gain = 1.0f;
    float down = 0.0f; // 下への寄せ
    uint32_t seedBase = 0u;
    uint32_t serialBase = 0u;
};

// 頭の後ろの体から、外と下へ、少しずつ遅らせて落ちる。
void AddBoltBurst(const SerpentState& serpent, SerpentLook& look, const BoltBurst& burst, SerpentBodyFrame& out) {
    if (burst.seconds < 0.0f || look.state.scriptSeconds < 0.0f)
        return;
    const int count = std::clamp(burst.count, 0, 6);
    for (int index = 0; index < count; ++index) {
        const uint32_t seed = static_cast<uint32_t>(index) + burst.seedBase;
        SerpentBolt bolt{};
        if (!SetPhase(bolt, burst.seconds - kRoarStagger * static_cast<float>(index), kRoarStrikeSeconds,
                      kRoarFadeSeconds))
            continue;
        Vec3 point;
        Vec3 tangent;
        BodyPoint(serpent, kRoarArcFrom + kRoarArcStep * static_cast<float>(index), point, tangent);
        // 体のまわりへ順に振り分け、下へ寄せる。
        const Vec3 outward = Around(tangent, Mix(seed, 41u));
        const Vec3 away = Normalize(Add(outward, Vec3{0.0f, -burst.down, 0.0f}), outward);
        bolt.origin = Add(point, Scale(outward, serpent.bodyRadius * kArcSurface));
        bolt.target = Add(bolt.origin, Scale(away, burst.reach * Lerp(0.75f, 1.25f, Unit(Mix(seed, 42u)))));
        bolt.radius = kRoarBurstRadius;
        bolt.serial = burst.serialBase + seed;
        SerpentBoltShape::Add(bolt, look, burst.gain, out);
        Register(look, bolt, burst.gain);
    }
}

// 吠えた時の雷。
void AddRoarBolts(const SerpentState& serpent, SerpentLook& look, SerpentBodyFrame& out) {
    AddBoltBurst(serpent, look,
                 {serpent.roarSeconds, look.showRoarBolts, look.showRoarReach, look.showRoarGain, kRoarDownBias,
                  kRoarSeedBase, kRoarSerialBase},
                 out);
}

// 拍 Final.Bolt の雷（回っている間）。
void AddShowBolts(const SerpentState& serpent, SerpentLook& look, SerpentBodyFrame& out) {
    AddBoltBurst(serpent, look,
                 {serpent.showBoltSeconds, look.showBoltCount, look.showBoltReach, look.showBoltGain, look.showBoltDown,
                  kShowBoltSeedBase, kShowBoltSerialBase},
                 out);
}

// 締めの吸い込み：引きが始まるたびに、体の口の側から遠い所まで、ひょうたんの口へ雷が走る（口で弾ける）。
// 口へ一斉に飛び込む気流の筋の合図（absorbImplodeTimer）も、ここで数え始める。
void AddAbsorbBolts(const SerpentState& serpent, SerpentLook& look, float dt, SerpentBodyFrame& out) {
    SerpentLookState& state = look.state;
    const float trigger = look.absorbBoltTrigger;
    const bool started = serpent.absorbSurge >= trigger && state.absorbSurgeSeen < trigger;
    state.absorbSurgeSeen = serpent.absorbSurge;
    if (started) {
        ++state.absorbBoltRound;
        state.absorbBoltSeconds = 0.0f;
        state.absorbImplodeTimer = 0.0f;
    } else {
        if (state.absorbBoltSeconds >= 0.0f)
            state.absorbBoltSeconds += dt;
        if (state.absorbImplodeTimer >= 0.0f)
            state.absorbImplodeTimer += dt;
    }
    if (state.absorbBoltSeconds < 0.0f || serpent.spineCount < 2 || serpent.presence <= 0.0f)
        return;
    const int count = std::clamp(look.absorbBoltCount, 0, 6);
    const float nearest = std::max(look.absorbBoltNear, 0.0f);
    const float farthest = std::max(look.absorbBoltFar, nearest);
    for (int index = 0; index < count; ++index) {
        const uint32_t seed = Mix(state.absorbBoltRound, static_cast<uint32_t>(index) + kAbsorbBoltSeedBase);
        SerpentBolt bolt{};
        if (!SetPhase(bolt, state.absorbBoltSeconds - look.absorbBoltStagger * static_cast<float>(index),
                      kRoarStrikeSeconds, kAbsorbFadeSeconds))
            continue;
        // 口の側から順に遠くへ（1 本ごとに少しずらす）。体が短くなった後は、頭から。
        const float u = (static_cast<float>(index) + Unit(Mix(seed, 51u)) * 0.6f) / static_cast<float>(count);
        Vec3 point;
        Vec3 tangent;
        BodyPoint(serpent, std::max(serpent.bodyLength - Lerp(nearest, farthest, u), 0.0f), point, tangent);
        const Vec3 outward = Around(tangent, Mix(seed, 52u));
        bolt.origin = Add(point, Scale(outward, serpent.bodyRadius * kArcSurface));
        bolt.target = serpent.absorbMouth;
        bolt.radius = look.absorbBoltBurst;
        bolt.serial = kAbsorbBoltSerialBase + state.absorbBoltRound * 8u + static_cast<uint32_t>(index);
        SerpentBoltShape::Add(bolt, look, look.absorbBoltGain, out);
        Register(look, bolt, look.absorbBoltGain);
    }
}

void ResetAbsorbBolts(SerpentLook& look) {
    SerpentLookState& state = look.state;
    state.absorbSurgeSeen = 0.0f;
    state.absorbBoltSeconds = -1.0f;
    state.absorbImplodeTimer = -1.0f;
}

} // namespace

void FinalShowShape::Build(const SerpentState* serpent, const FinalPhase* final, SerpentLook& look, float dt,
                           SerpentBodyFrame& out) {
    Track(serpent, look, dt);
    look.state.showStrikeCount = 0;
    if (!look.lookEnabled)
        return;
    if (final != nullptr)
        AddTracer(*final, look, out);
    if (serpent != nullptr && serpent->mode == SerpentMode::Absorbed)
        AddAbsorbBolts(*serpent, look, dt, out);
    else
        ResetAbsorbBolts(look);
    if (serpent == nullptr || serpent->mode != SerpentMode::Scripted)
        return;
    AddSplash(*serpent, look, out);
    AddArcs(*serpent, look, out);
    AddRoarBolts(*serpent, look, out);
    AddShowBolts(*serpent, look, out);
}

} // namespace Project_TD2_2
