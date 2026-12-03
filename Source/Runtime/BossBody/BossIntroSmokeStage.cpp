#include "BossIntroSmokeDetail.h"

#include <cmath>

#include "BossIntroActor.h"
#include "BossIntroSmokeCues.h"
#include "BossIntroSmokeShape.h"

namespace Project_TD2_2::BossIntroSmokeDetail {

using namespace BossBodyFluidIds;
using namespace BossBodyMath;
using namespace BossIntroSmokeCues;
using namespace BossIntroSmokeFeed;
using namespace BossIntroSmokeShape;

namespace {

void SubmitBackdropWall(const Feed& feed, const BossIntro& intro, float showSeconds, float ramp, float sunk, Vec3 feet,
                        Vec3 forward, Vec3 left) {
    const float wall = intro.introBackdropAmount * 0.7f * ramp / static_cast<float>(kBackdropWisps);
    for (int k = 0; k < kBackdropWisps; ++k) {
        const uint64_t id = kBackdropId + static_cast<uint64_t>(k);
        const float side = k % 2 == 0 ? 1.0f : -1.0f;
        const float run = static_cast<float>(k) / static_cast<float>(kBackdropWisps) + showSeconds * kBackdropSpeed;
        const float phase = run - std::floor(run);
        // 主役の真横（70 度）から真後ろの近く（170 度）へ。弧そのものも、ゆっくり前後へずれる（壁を一つ所に留めない）。
        const float wander =
            kBackdropWander * std::sin(showSeconds * kBackdropWanderSpeed + 1.3f * static_cast<float>(k));
        const float angle = (Lerp(70.0f, 170.0f, phase) + wander) * kRadiansPerDegree;
        const Vec3 out = Add(Mul(forward, std::cos(angle)), Mul(left, side * std::sin(angle)));
        const Vec3 along = Add(Mul(forward, -std::sin(angle)), Mul(left, side * std::cos(angle)));
        Wisp wisp{};
        wisp.at = Add(feet, Add(Mul(out, kBackdropRadius + 0.9f * feed.Roll(id, 4u)),
                                Up(Lerp(0.4f + 4.8f * feed.Roll(id, 5u), -kTipSlitDepth, sunk))));
        wisp.spread = 0.5f * (1.0f - sunk);
        wisp.radius = Lerp(0.55f, kWispRadiusMin, sunk);
        wisp.velocity = Add(Mul(along, 2.0f), Up(1.2f));
        wisp.gust = 1.5f;
        wisp.heat = 0.9f;
        feed.Smoke(id, wisp, wall * Lerp(1.0f, kTipWallSunkGain, sunk));
    }
}

} // namespace

// 見得の黒い霧（抜刀の後から演技の終わりまで）：主役の両脇から後ろへ回り込みながら立ち上がる壁（点は弧に沿って走り、
// 力がゆっくりした渦と上昇をつくる）と、両脇の地面を前へ這い出す霧（こちらへ迫って来る）。主役の前へは入れない
// （体の周りの薄い煙は、別に消し続けている）。
void Backdrop(const Feed& feed, const BossIntro& intro) {
    const BossIntroState& state = intro.state;
    const float since = Since(state, Kind::SwordOut);
    // 霧が晴れ始めたら、もう足さない。
    if (Since(state, Kind::SmokeDisperse) >= 0.0f)
        return;
    if (since < kBackdropAt || intro.introBackdropAmount <= 0.0f)
        return;
    const float ramp = Smooth((since - kBackdropAt) / kBackdropRise);
    // 剣先の寄りの段がある演出：抜刀の段が終わった後も、弱い風を残す（霧が一つ所に立ち続けず、流れて行く。段の間は
    // DrawSpill が吹かせている）。
    const bool tip = Has(state, Kind::SwordTip);
    float drawSeconds = 0.0f;
    if (tip && CueLocal(state, Kind::SwordOut, drawSeconds) < 0.0f)
        TipWind(feed, intro, kTipWindGustLow * kTipWindBreeze, kTipWindGustWide * kTipWindBreeze, kTipWindGustBack);
    // 同じ演出：出始めの間は、点を地面の下へ沈めておく（霧が、主役の周りの地面から幕になって立ちのぼる。空中の点から
    // 出すと、出始めが黒い球に見える）。霧が立ってから、元の高さへ上げる。sunk＝沈めている割合。
    const float sunk = tip ? 1.0f - Smooth((since - kBackdropAt - kTipWallSunkHold) / kTipWallSunkRise) : 0.0f;
    const Vec3 feet = BossIntroSmoke::FeetWorld(intro);
    const Vec3 forward = Forward(state.yaw);
    const Vec3 left = Tangent(forward);
    if (sunk > 0.0f) {
        // 霧の立つ所（両脇と後ろ）の空気を温める：沈めた点からは温度がほとんど入らない。
        const Vec3 around[3] = {Mul(left, kTipWallWarmAway), Mul(left, -kTipWallWarmAway),
                                Mul(forward, -kTipWallWarmAway)};
        for (uint64_t k = 0; k < 3u; ++k)
            feed.Warm(kBackdropId + 15 + k, Add(feet, Add(around[k], Up(kTipWallWarmHeight))), kTipWallWarmRadius,
                      kTipWallWarmHeat * sunk);
    }
    SubmitBackdropWall(feed, intro, state.showSeconds, ramp, sunk, feet, forward, left);
    const float drift = state.showSeconds * kBackdropWanderSpeed;
    for (int k = 0; k < 2; ++k) {
        const float side = k == 0 ? 1.0f : -1.0f;
        const uint64_t id = kBackdropId + 8 + static_cast<uint64_t>(k);
        // 力の向きと強さを左右で別々に揺らす（霧が同じ形のまま立ち続けない）。
        const float sway = std::sin(drift * 1.4f + side * 1.7f);
        // 両脇の地面を前へ這い出す霧。
        Wisp wisp{};
        wisp.at = Add(feet, Add(Add(Mul(left, side * 2.4f), Mul(forward, -0.6f + 1.2f * feed.Roll(id, 4u))),
                                Up(Lerp(0.25f, -kTipSlitDepth, sunk))));
        wisp.spread = 0.25f * (1.0f - sunk);
        wisp.radius = 0.38f;
        wisp.velocity = Mul(forward, 3.0f);
        wisp.gust = 1.0f;
        feed.Smoke(id, wisp, intro.introBackdropAmount * 0.15f * ramp * Lerp(1.0f, kTipWallSunkGain, sunk));
        // 脇の霧を後ろへ巻き上げる流れと、地面の霧を前へ押し出す流れ。
        feed.Blow(kBackdropId + 10 + static_cast<uint64_t>(k), Add(feet, Add(Mul(left, side * 3.0f), Up(2.6f))), 3.2f,
                  Normalize(Add(Add(Mul(forward, -1.0f), Mul(left, side * 0.4f * sway)), Up(0.35f + 0.3f * sway))),
                  kBackdropSwirl * ramp, FluidChannels::kIntroSmoke);
        feed.Blow(kBackdropId + 12 + static_cast<uint64_t>(k), Add(feet, Add(Mul(left, side * 2.6f), Up(0.4f))), 2.4f,
                  forward, kBackdropCreep * ramp * (0.6f + 0.4f * sway), FluidChannels::kIntroSmoke);
    }
    // 後ろの壁を持ち上げ、主役の上へ少し覆いかぶさらせる。
    feed.Blow(kBackdropId + 14, Add(feet, Add(Mul(forward, -3.2f), Up(3.0f))), 3.5f,
              Normalize(Add(Add(Up(1.0f), Mul(forward, 0.2f)), Mul(left, 0.35f * std::sin(drift)))),
              kBackdropLift * ramp, FluidChannels::kIntroSmoke);
}

// 主役から外へ、黒い霧を流す力（周りの 6 か所から、外へ少し上へ）。strength は 0〜1。
void DisperseFlow(const Feed& feed, const BossIntro& intro, float strength) {
    if (strength <= 0.0f)
        return;
    const Vec3 feet = BossIntroSmoke::FeetWorld(intro);
    for (int k = 0; k < kDisperseBlows; ++k) {
        const Vec3 out = Around(2.0f * kPi * (static_cast<float>(k) + 0.5f) / static_cast<float>(kDisperseBlows));
        feed.Blow(kDisperseId + static_cast<uint64_t>(k), Add(feet, Add(Mul(out, 2.6f), Up(2.2f))), 4.2f,
                  Normalize(Add(out, Up(0.25f))), intro.introDisperseBlow * strength, FluidChannels::kIntroSmoke);
    }
}

// 見得の終わり（拍 Smoke.Disperse）：黒い霧が主役から外へ流れて、薄れて行く。音も衝撃も付けない。流れはゆっくり立ち
// 上げ（いきなり吹き飛ばさない）、押し出した先で薄める。演技の後は、BossIntroSmoke::Render が同じ流れのまま消し切る。
void Disperse(const Feed& feed, BossIntro& intro) {
    BossIntroState& state = intro.state;
    float duration = 0.0f;
    const float local = CueLocal(state, Kind::SmokeDisperse, duration);
    if (local < 0.0f)
        return;
    const float u = local / duration;
    const Vec3 feet = BossIntroSmoke::FeetWorld(intro);
    if (state.dispersePush) {
        state.dispersePush = false;
        feed.Burst(kDisperseId + 6, Add(feet, Up(2.5f)), kDisperseRadius, kDisperseBurst, FluidChannels::kIntroSmoke);
        feed.Burst(kDisperseId + 7, feet, kDisperseRadius * 1.5f, intro.introDisperseFogPush, FluidChannels::kFog);
    }
    DisperseFlow(feed, intro, Smooth(u * 2.5f));
    // 押し出した先（周り）で薄める。後半は真ん中も。
    const float fade = kDisperseFade * Smooth(u * 1.5f);
    for (int k = 0; k < 4; ++k) {
        const Vec3 out = Around(0.5f * kPi * static_cast<float>(k));
        feed.Absorb(kDisperseId + 8 + static_cast<uint64_t>(k), Add(feet, Add(Mul(out, 6.5f), Up(3.0f))), 6.0f, fade);
    }
    feed.Absorb(kDisperseId + 12, Add(feet, Up(3.5f)), 7.0f, fade * Smooth(u * 2.0f - 0.6f));
}

// 舞台の煙を消す（刀の根元・体の周り）。吸収は中心から離れるほど弱いので、何か所かに置く。
void Clear(const Feed& feed, const BossIntro& intro, float rate) {
    const BossIntroState& state = intro.state;
    const Vec3 entry = BossIntroActor::SwordEntry(intro);
    const Vec3 feet = BossIntroSmoke::FeetWorld(intro);
    feed.Absorb(kClearId, Add(entry, Vec3{0.0f, 4.0f, 0.0f}), 9.0f, rate);
    feed.Absorb(kClearId + 1, Add(feet, Vec3{0.0f, 3.0f, 0.0f}), 8.0f, rate);
    const Vec3 corners[4] = {{7.0f, 2.0f, 0.0f}, {-7.0f, 2.0f, 0.0f}, {0.0f, 2.0f, 7.0f}, {0.0f, 2.0f, -7.0f}};
    for (int k = 0; k < 4; ++k)
        feed.Absorb(kClearId + 2 + static_cast<uint64_t>(k), Add(state.origin, corners[k]), 7.0f, rate);
}

} // namespace Project_TD2_2::BossIntroSmokeDetail
