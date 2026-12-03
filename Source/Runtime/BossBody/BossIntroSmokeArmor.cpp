#include "BossIntroSmokeDetail.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "BossHelmGlowData.h"
#include "BossIntroActor.h"
#include "BossIntroSmokeCues.h"
#include "BossIntroSmokeShape.h"
#include "../Boss/BossVfx.h"
#include "../Common/VfxParameters.h"

namespace Project_TD2_2::BossIntroSmokeDetail {

using namespace BossBodyFluidIds;
using namespace BossBodyMath;
using namespace BossIntroSmokeCues;
using namespace BossIntroSmokeFeed;
using namespace BossIntroSmokeShape;

// 地を走る煙の頭：進む向き travel に細長い箱の中へ、点を散らして入れる。量を細かく不揃いに脈打たせる（尾が一様な筒に
// ならず、塊の連なりになる）。頭は場の霧をかき分けて走る。
static void StreakHead(const Feed& feed, const BossIntro& s, Vec3 head, Vec3 travel, Vec3 side, float speed,
                       float local) {
    // 量は、ゆっくり揺らすだけ（細かく脈打たせると、尾が跳ぶように伸びて見える）。
    const float pulse = 0.85f + 0.15f * std::sin(local * 2.0f);
    const float mass = s.introStreakAmount * kStreakPerMeter * std::max(kStreakSlowest, speed) * pulse;
    feed.Burst(kStreakId + 6, head, kStreakFogRadius, kStreakFogPush, FluidChannels::kFog);
    for (int k = 0; k < kStreakWisps; ++k) {
        const uint64_t id = kStreakId + static_cast<uint64_t>(k);
        const Vec3 j = feed.Jitter(id, 3u);
        Wisp wisp{};
        wisp.at = Add(head, Add(Add(Mul(travel, 0.4f * j.x), Mul(side, 0.45f * j.z)), Up(0.38f + 0.26f * j.y)));
        wisp.radius = 0.25f;
        wisp.velocity =
            Add(Add(Mul(travel, kStreakCarry), Mul(side, 2.0f * j.z)), Up(0.6f + 1.4f * std::max(0.0f, j.y)));
        wisp.gust = 2.0f;
        wisp.heat = kStreakHeat;
        feed.Smoke(id, wisp, mass / static_cast<float>(kStreakWisps), FluidChannels::kIntroStreak);
    }
}

// 地を走る煙が鎧に着いた後：鎧の周りを回りながら、内へ巻き込む（鎧を包む渦になる）。
static void Wrap(const Feed& feed, const BossIntro& s, Vec3 armor, float since) {
    const float w = 1.0f - since / kWrapSeconds;
    for (int k = 0; k < kWrapWisps; ++k) {
        const uint64_t id = kWrapId + static_cast<uint64_t>(k);
        const Vec3 out =
            Around(since * kWrapTurn + 2.0f * kPi * static_cast<float>(k) / static_cast<float>(kWrapWisps));
        Wisp wisp{};
        wisp.at = Add(armor, Add(Mul(out, 1.3f), Up(0.3f)));
        wisp.spread = 0.2f;
        wisp.radius = 0.26f;
        wisp.velocity = Add(Add(Mul(Tangent(out), 5.0f), Mul(out, -2.0f)), Up(0.8f));
        wisp.gust = 1.5f;
        wisp.heat = 0.8f;
        feed.Smoke(id, wisp, s.introWrapAmount * w / static_cast<float>(kWrapWisps));
    }
}

// 地を走って鎧に着き、鎧を包む煙。刀の向こう（カメラの後ろ）から来て、刀の横を抜ける。道に沿って置いた細長い格子の域
// （BossIntroStreak。局所 +X が道の向き。動かさない）へ、走る頭の所から煙を入れる：入れた煙はその場に残って渦を巻き、
// 頭の後ろに乱れた尾を引く。着いたら、舞台の域に鎧を包む煙を足す。
void Streak(HIKARI::WorldView& world, const Feed& feed, BossIntro& intro, float seconds) {
    const BossIntro& s = intro;
    BossIntroState& state = intro.state;
    const BossIntroActorState& a = state.actor;
    float duration = 0.0f;
    const float local = state.phase == BossIntroPhase::Show && !state.skipped && a.socketsValid
                            ? CueLocal(state, Kind::SmokeStreak, duration)
                            : -1.0f;
    if (local >= 0.0f) {
        if (!state.streakSet) {
            // 道は拍の始めに決めて、域を動かさない。
            state.streakSet = true;
            state.streakTo = Ground(state, Lerp(a.hips.position, a.chest.position, 0.5f));
            const Vec3 sword = BossIntroActor::SwordEntry(intro);
            state.streakFrom = Add(sword, Mul(FlatNormalize(Sub(sword, state.streakTo)), s.introStreakLead));
        }
        const Vec3 armor = state.streakTo;
        const Vec3 from = state.streakFrom;
        const Vec3 along = FlatNormalize(Sub(from, armor));
        const Vec3 side = Tangent(along);
        const float run = duration * kStreakRunShare;
        const float u = std::min(1.0f, local / std::max(kTiny, run));
        const auto path = [&](float v) {
            return Add(Lerp(from, armor, FillCurve(v)),
                       Mul(side, s.introStreakSwerve * std::sin(v * kPi * kStreakWeave) * (1.0f - v)));
        };
        const Vec3 head = path(u);
        const Vec3 step = Sub(path(std::min(1.0f, u + 0.01f)), head);
        // 頭の速さ (m/秒)。速い所でも道の 1 m あたりに置く煙の濃さが変わらないよう、量に掛ける。
        const float speed = Length(step) / std::max(kTiny, 0.01f * run);
        state.streakFade = 0.0f;
        const float since = local - run;
        if (since < 0.0f)
            StreakHead(feed, s, head, Normalize(step, Mul(along, -1.0f)), side, speed, local);
        else if (since < kWrapSeconds)
            Wrap(feed, s, armor, since);
    } else {
        // 拍が終わった後：残った尾が薄れるまで域を置いておき、それから止める（飛ばした時はすぐ止める）。
        if (!state.streakHandle.IsValid())
            return;
        state.streakFade += std::max(0.0f, seconds);
        if (state.skipped || state.streakFade >= kStreakFadeSeconds) {
            BossVfx::StopHandle(world, state.streakHandle);
            return;
        }
    }
    if (!s.introStreakEffect.IsSet() || !state.streakSet)
        return;
    // 域は道の真ん中に、道の向き（局所 +X）へ向けて置く。
    const Vec3 way = Sub(state.streakTo, state.streakFrom);
    BossVfx::StartOrSend(
        world, state.streakHandle, VfxPlayback::Reference(s.introStreakEffect),
        BossVfx::Placed(Lerp(state.streakFrom, state.streakTo, 0.5f), 1.0f, YawRotation(std::atan2(-way.z, way.x))),
        {});
}

// 鎧を引き起こす煙（Smoke.Rise）：倒れた鎧の軸（足元 → 胸の上）の周りを回りながら、ねじれた柱になって上へ抜ける。
// 鎧は、上へ抜ける煙に吊られて起きる。初めに強く噴いて、起き上がるにつれて細る。
static void Rise(const Feed& feed, const BossIntro& intro) {
    const BossIntroState& state = intro.state;
    const BossIntroActorState& a = state.actor;
    float duration = 0.0f;
    const float local = CueLocal(state, Kind::SmokeRise, duration);
    if (local < 0.0f || !a.socketsValid)
        return;
    const float u = local / duration;
    const float mass = intro.introRiseAmount * (1.0f - u) * (1.0f - u) / static_cast<float>(kRiseWisps);
    const Vec3 ground = Ground(state, a.hips.position);
    const Vec3 top = Add(a.chest.position, Up(kRiseAbove));
    for (int k = 0; k < kRiseWisps; ++k) {
        const uint64_t id = kRiseId + static_cast<uint64_t>(k);
        const float height = feed.Roll(id, 5u);
        const Vec3 out = Around(state.showSeconds * kRiseTwist + feed.Roll(id, 6u) +
                                2.0f * kPi * static_cast<float>(k) / static_cast<float>(kRiseWisps));
        Wisp wisp{};
        // 低い所ほど多く（高さの二乗で配る）。
        wisp.at = Add(Lerp(Add(ground, Up(0.25f)), top, height * height), Mul(out, kRiseRing));
        wisp.spread = 0.22f;
        wisp.radius = 0.27f;
        wisp.velocity =
            Add(Add(Up(kRiseSpeed * (0.6f + 0.5f * height)), Mul(Tangent(out), kRiseSwirl)), Mul(out, -1.0f));
        wisp.gust = 2.0f;
        wisp.heat = kRiseHeat;
        feed.Smoke(id, wisp, mass);
    }
    // 柱を引き上げる力（鎧の軸の真ん中あたりで、上へ。細るのに合わせて弱める）。
    feed.Blow(kRiseId + 6, Lerp(ground, top, 0.4f), kRisePushRadius, {0.0f, 1.0f, 0.0f}, kRisePush * (1.0f - u),
              FluidChannels::kIntroSmoke);
    feed.Warm(kWarmId + 4, Add(top, Up(kRiseChimneyRadius * 0.6f)), kRiseChimneyRadius, kRiseChimneyHeat * (1.0f - u));
}

// 腕の煙 1 本：肩 → 肘 → 手首の折れ線の上の、reach（0〜1）までの所へ点を散らす（伸びていく腕）。mass＝片腕の総量。
static void Arm(const Feed& feed, uint64_t id, Vec3 shoulder, Vec3 elbow, Vec3 wrist, float reach, int count,
                float mass, float radius) {
    if (mass <= 0.0f || reach <= 0.0f)
        return;
    const float upper = Length(Sub(elbow, shoulder));
    const float total = std::max(kTiny, upper + Length(Sub(wrist, elbow)));
    for (int k = 0; k < count; ++k) {
        const uint64_t point = id + static_cast<uint64_t>(k);
        const float along = (static_cast<float>(k) + feed.Roll(point, 4u)) / static_cast<float>(count) * reach * total;
        const bool first = along < upper;
        Wisp wisp{};
        wisp.at = first ? Lerp(shoulder, elbow, along / std::max(kTiny, upper))
                        : Lerp(elbow, wrist, (along - upper) / std::max(kTiny, total - upper));
        wisp.spread = 0.06f;
        wisp.radius = radius;
        wisp.velocity = Mul(Normalize(first ? Sub(elbow, shoulder) : Sub(wrist, elbow)), kArmFlow);
        wisp.gust = 0.8f;
        wisp.heat = kArmHeat;
        feed.Smoke(point, wisp, mass / static_cast<float>(count));
    }
}

// 両腕の煙：手甲が付く前は、肩から手首へ伸びていく濃い煙の腕（右は Smoke.Tendril、左は Smoke.TendrilLeft の拍）。
// 付いた後は、鎧と手甲をつなぐ細い煙。
static void Arms(const Feed& feed, const BossIntro& intro) {
    const BossIntro& s = intro;
    const BossIntroState& state = intro.state;
    const BossIntroActorState& a = state.actor;
    if (!a.socketsValid)
        return;
    float duration = 0.0f;
    const bool rightOn = a.attached[static_cast<size_t>(BossIntroPart::GauntletRight)];
    const bool leftOn = a.attached[static_cast<size_t>(BossIntroPart::GauntletLeft)];
    const float right = CueLocal(state, Kind::SmokeTendril, duration);
    const float left = CueLocal(state, Kind::SmokeTendrilLeft, duration);
    if (rightOn)
        Arm(feed, kArmId, a.rightShoulder.position, a.rightElbow.position, a.rightHand.position, 1.0f,
            kArmWispsAttached, s.introArmAmount, 0.22f);
    else if (right >= 0.0f)
        Arm(feed, kArmId, a.rightShoulder.position, a.rightElbow.position, a.rightHand.position,
            Smooth(right / kArmReachSeconds), kArmWisps, s.introTendrilAmount, 0.25f);
    if (leftOn)
        Arm(feed, kArmId + 4, a.leftShoulder.position, a.leftElbow.position, a.leftHand.position, 1.0f,
            kArmWispsAttached, s.introArmAmount, 0.22f);
    else if (left >= 0.0f)
        Arm(feed, kArmId + 4, a.leftShoulder.position, a.leftElbow.position, a.leftHand.position,
            Smooth(left / kArmReachSeconds), kArmWisps, s.introTendrilAmount, 0.25f);
}

// 落ちている手甲を呼ぶ煙：痙攣の段の間、肩の下の地面から手甲へ、地を這う細い煙が伸びて行く（届くと手甲が震える）。
// 飛んでいる間は、手甲が煙を引く。
static void Call(const Feed& feed, const BossIntro& intro, BossIntroPart part, Vec3 shoulder, uint64_t id) {
    const BossIntroState& state = intro.state;
    const BossIntroActorState& a = state.actor;
    const size_t index = static_cast<size_t>(part);
    if (a.attached[index] || !a.socketsValid)
        return;
    const Vec3 at = a.partAt[index];
    const float amount = intro.introTendrilAmount;
    // 震えている間・飛び立つ間は、場の霧を手甲の周りから押しのける（低い霧の中でも手甲が読める）。
    if (a.fly[index] > 0.0f || a.twitch[index] > 0.0f)
        feed.Burst(id + 7, Ground(state, at), kCallFogRadius, kCallFogPush, FluidChannels::kFog);
    if (a.fly[index] > 0.0f) {
        for (uint64_t k = 0; k < 2; ++k) {
            Wisp wisp{};
            wisp.at = at;
            wisp.spread = 0.14f;
            wisp.radius = 0.22f;
            wisp.gust = 1.5f;
            wisp.heat = 0.5f;
            feed.Smoke(id + k, wisp, amount * 0.25f);
        }
        return;
    }
    if (a.twitch[index] <= 0.0f)
        return;
    const Vec3 from = Ground(state, shoulder);
    const Vec3 to = Ground(state, at);
    const float reach = Smooth(a.twitch[index] * kCallReachShare);
    for (int k = 0; k < kCallWisps; ++k) {
        const uint64_t point = id + 2 + static_cast<uint64_t>(k);
        const float along = (static_cast<float>(k) + feed.Roll(point, 4u)) / static_cast<float>(kCallWisps) * reach;
        Wisp wisp{};
        wisp.at = Add(Lerp(from, to, along), Up(0.2f));
        wisp.spread = 0.08f;
        wisp.radius = 0.22f;
        wisp.velocity = Mul(FlatNormalize(Sub(to, from)), 2.0f);
        wisp.gust = 0.6f;
        feed.Smoke(point, wisp, amount * 0.5f / static_cast<float>(kCallWisps));
    }
}

// 手甲が腕に付いた瞬間：手首の継ぎ目から、前腕の周りへ輪に噴く（叩き込まれて、中の煙が継ぎ目から押し出される）。
static void Puff(const Feed& feed, const BossIntro& intro, Kind kind, Vec3 wrist, Vec3 elbow, uint64_t id) {
    float duration = 0.0f;
    const float local = CueLocal(intro.state, kind, duration);
    if (local < 0.0f || local >= kPuffSeconds)
        return;
    const Vec3 axis = Normalize(Sub(wrist, elbow), {0.0f, -1.0f, 0.0f});
    const Vec3 side = Perpendicular({1.0f, 0.0f, 0.0f}, axis);
    const Vec3 over = Cross(axis, side);
    for (int k = 0; k < kPuffWisps; ++k) {
        const uint64_t point = id + static_cast<uint64_t>(k);
        // 短い噴きの間に、点は輪の自分の持ち分を端から端まで掃く（止まった点は、小さな球の粒に見える）。
        const float angle =
            2.0f * kPi * (static_cast<float>(k) + local / kPuffSeconds) / static_cast<float>(kPuffWisps);
        const Vec3 out = Add(Mul(side, std::cos(angle)), Mul(over, std::sin(angle)));
        Wisp wisp{};
        wisp.at = Add(Sub(wrist, Mul(axis, 0.15f)), Mul(out, 0.22f));
        wisp.spread = 0.05f;
        wisp.radius = 0.22f;
        wisp.velocity = Add(Mul(out, kPuffSpeed), Mul(axis, -1.5f));
        wisp.gust = 1.5f;
        wisp.heat = 1.0f;
        feed.Smoke(point, wisp, intro.introPuffAmount / static_cast<float>(kPuffWisps));
    }
}

// 兜を手の高さまで持ち上げる煙の柱（Smoke.HelmLift）：兜の下の地面から、ねじれながら立って兜を下から支える。
static void Lift(const Feed& feed, const BossIntro& intro) {
    const BossIntroState& state = intro.state;
    const BossIntroActorState& a = state.actor;
    float duration = 0.0f;
    const float local = CueLocal(state, Kind::HelmLift, duration);
    if (local < 0.0f)
        return;
    const size_t part = static_cast<size_t>(BossIntroPart::Helm);
    const Vec3 helm = a.attached[part] && a.socketsValid ? a.head.position : a.partAt[part];
    const Vec3 ground = Ground(state, helm);
    const float fade = Smooth(local / 0.6f) * Smooth((duration - local) / 0.8f);
    const float height = std::max(0.3f, helm.y - 0.4f - ground.y);
    for (int k = 0; k < kLiftWisps; ++k) {
        const uint64_t id = kLiftId + static_cast<uint64_t>(k);
        const float share = (static_cast<float>(k) + feed.Roll(id, 4u)) / static_cast<float>(kLiftWisps);
        const Vec3 out = Around(state.showSeconds * kLiftTwist + kPi * static_cast<float>(k));
        Wisp wisp{};
        wisp.at = Add(ground, Add(Up(0.15f + share * height), Mul(out, 0.16f)));
        wisp.spread = 0.05f;
        wisp.radius = 0.22f;
        wisp.velocity = Add(Up(2.2f + 1.2f * share), Mul(Tangent(out), 1.6f));
        wisp.gust = 0.6f;
        wisp.heat = 1.5f;
        feed.Smoke(id, wisp, intro.introLiftAmount * fade / static_cast<float>(kLiftWisps));
    }
}

// 兜が頭に収まった瞬間の襟：兜の後ろ半分の弧から外へ噴く。冷たい煙なので、肩を越えて鎧を伝い落ちる。顔の前へは
// 噴かない（目の灯りと兜を煙で隠さない）。
static void SeatCollar(const Feed& feed, const BossIntro& intro, Vec3 collar, Vec3 face, float local) {
    const float arc = 2.0f * kPi - 2.0f * kSeatFrontGapDegrees * kRadiansPerDegree;
    const float back = YawOf(face) + kPi;
    for (int k = 0; k < kSeatRing; ++k) {
        const uint64_t id = kSeatId + static_cast<uint64_t>(k);
        // 噴きの間に、点は弧の自分の持ち分を端から端まで掃く。
        const float share = (static_cast<float>(k) + local / kSeatBurstSeconds) / static_cast<float>(kSeatRing);
        const Vec3 out = Around(back + (share - 0.5f) * arc);
        Wisp wisp{};
        wisp.at = Add(collar, Mul(out, 0.7f));
        wisp.spread = 0.08f;
        wisp.radius = 0.24f;
        wisp.velocity = Add(Mul(out, kSeatRingSpeed * (0.7f + 0.6f * feed.Roll(id, 5u))), Up(-1.0f));
        wisp.gust = 2.0f;
        feed.Smoke(id, wisp, intro.introSeatBurstAmount / static_cast<float>(kSeatRing));
    }
}

// 兜が頭に収まった瞬間：襟から煙が噴き、面頬の隙間から前へ細く噴き出し、周りが外へ押される。
static void Seat(const Feed& feed, BossIntro& intro) {
    BossIntroState& state = intro.state;
    const BossIntroActorState& a = state.actor;
    float duration = 0.0f;
    const float local = CueLocal(state, Kind::HelmSeat, duration);
    if (local < 0.0f || !a.socketsValid)
        return;
    const Vec3 collar = Add(a.head.position, Up(-kSeatCollarDrop));
    if (local < kSeatBurstSeconds)
        SeatCollar(feed, intro, collar, FlatNormalize(Rotate(a.head.rotation, {0.0f, 0.0f, 1.0f})), local);
    // 面頬の隙間から前へ：兜が叩き込まれて、中の煙が隙間から細く噴き出す（顔の前を塞がない細さと短さ）。
    if (local < kSeatJetSeconds) {
        const Vec3 forward = Rotate(a.head.rotation, {0.0f, 0.0f, 1.0f});
        const Vec3 side = Rotate(a.head.rotation, {1.0f, 0.0f, 0.0f});
        const Vec3 visor = Add(a.head.position, Add(Mul(forward, kSeatJetForward), Up(kSeatJetHeight)));
        for (int k = 0; k < kSeatJets; ++k) {
            const float across = (static_cast<float>(k) / static_cast<float>(kSeatJets - 1) - 0.5f) * kSeatJetWidth;
            Wisp wisp{};
            wisp.at = Add(visor, Mul(side, across));
            wisp.spread = 0.03f;
            wisp.radius = 0.2f;
            wisp.velocity = Add(Mul(forward, kSeatJetSpeed), Mul(side, across * 4.0f));
            wisp.gust = 1.0f;
            wisp.heat = 0.8f;
            feed.Smoke(kSeatId + 8 + static_cast<uint64_t>(k), wisp,
                       intro.introSeatBurstAmount * kSeatJetShare / static_cast<float>(kSeatJets));
        }
    }
    if (state.smokeSeatPush) {
        state.smokeSeatPush = false;
        feed.Burst(kSeatId + 11, collar, 5.0f, 7.0f, FluidChannels::kIntroSmoke);
        // 足元の場の霧を、輪に押しのける（叩き込んだ重さが地面まで伝わる）。
        feed.Burst(kSeatId + 12, BossIntroSmoke::FeetWorld(intro), kSeatFogRadius, kSeatFogPush, FluidChannels::kFog);
    }
}

// 刀へ歩く一歩（拍 Step）：足元から黒い煙が滲み出て、自分でゆっくり立ち上がる（一歩ごとに噴き出させない）。場の霧は
// 少し押しのける。
static void Step(const Feed& feed, const BossIntro& intro) {
    float duration = 0.0f;
    const float local = CueLocal(intro.state, Kind::Step, duration);
    if (local < 0.0f || local > kStepSeconds)
        return;
    const Vec3 feet = BossIntroSmoke::FeetWorld(intro);
    for (int k = 0; k < kStepWisps; ++k) {
        const uint64_t id = kStepId + static_cast<uint64_t>(k);
        const Vec3 out =
            Around(2.0f * kPi * (static_cast<float>(k) + local / kStepSeconds) / static_cast<float>(kStepWisps));
        Wisp wisp{};
        wisp.at = Add(feet, Add(Mul(out, 0.5f), Up(0.18f)));
        wisp.spread = 0.1f;
        wisp.radius = 0.22f;
        wisp.velocity = Add(Mul(out, kStepSpeed), Up(kStepRise));
        wisp.gust = 0.8f;
        wisp.heat = kStepHeat;
        feed.Smoke(id, wisp, intro.introStepAmount / static_cast<float>(kStepWisps));
    }
    if (local < kStepPushSeconds)
        feed.Burst(kStepId + 5, feet, kStepFogRadius, kStepFogPush, FluidChannels::kFog);
}

// 目の炎：目が灯ってから演技の終わりまで、面頬の左右の隙間から青白い炎が細く立つ。兜の前に付いて動く細かい流体の域
// （BossEyeFire。格 3 cm。空気は世界に残るので、頭が動くと炎が後ろへ流れる）へ、熱い煙を細く入れ続ける。目が灯る拍
// （Eyes）の間は強く噴いて、引いて行く。光そのものは兜の中の灯（BossBodyAccents）。
void EyeFire(HIKARI::WorldView& world, const Feed& feed, BossIntro& intro) {
    const BossIntro& s = intro;
    BossIntroState& state = intro.state;
    const BossIntroActorState& a = state.actor;
    if (state.phase != BossIntroPhase::Show || state.skipped || !state.eyesLit || !a.socketsValid ||
        !s.introEyeFireEffect.IsSet() || s.introEyeFireAmount <= 0.0f) {
        if (state.eyeFireHandle.IsValid())
            BossVfx::StopHandle(world, state.eyeFireHandle);
        return;
    }
    // 置き場所は、兜そのものの置き場所（兜の原点と傾き）と、模型から取った隙間の帯（BossHelmGlowData）で決める。
    BossBodyPose pose{};
    (void)BossIntroActor::Pose(intro, pose);
    const BossBodyPlacement& helm = pose.head;
    const auto point = [&helm](Vec3 local) {
        return Add(helm.position, Rotate(helm.rotation, Mul(local, BossHelmGlowData::kActorHelmScale)));
    };
    const Vec3 forward = Rotate(helm.rotation, {0.0f, 0.0f, 1.0f});
    const Vec3 side = Rotate(helm.rotation, {1.0f, 0.0f, 0.0f});
    BossVfx::StartOrSend(world, state.eyeFireHandle, VfxPlayback::Reference(s.introEyeFireEffect),
                         BossVfx::Placed(point(BossHelmGlowData::kVisorCentre), 1.0f, helm.rotation), {});
    float duration = 0.0f;
    const float local = CueLocal(state, Kind::Eyes, duration);
    const float burst = local >= 0.0f ? (1.0f - local / duration) * (1.0f - local / duration) : 0.0f;
    const float strength = std::min(kEmitStrengthMax, s.introEyeFireAmount * (1.0f + kEyeBurst * burst) /
                                                          (kEmitVolume * kEyeRadius * kEyeRadius * kEyeRadius));
    for (int k = 0; k < 2; ++k) {
        const uint64_t id = kEyeId + static_cast<uint64_t>(k);
        const float across = k == 0 ? -kEyeApart : kEyeApart;
        // 目尻から外の上へ流れる。置き場所は隙間の中で少し揺れる。
        const Vec3 at =
            Add(point({across, BossHelmGlowData::kVisorCentre.y, BossHelmGlowData::kVisorCentre.z + kEyeForward}),
                Mul(feed.Jitter(id, 21u), 0.015f));
        const Vec3 velocity = Add(Add(Mul(forward, 0.9f), Up(2.4f + 2.6f * burst)), Mul(side, across * 3.0f));
        feed.Send(id, Fluid::Emit, at, {kEyeRadius, kEyeHeat, 0.0f}, velocity, strength, 0.0f, FluidChannels::kEyeFire);
    }
}

void ArmorCues(const Feed& feed, BossIntro& intro) {
    const BossIntroActorState& a = intro.state.actor;
    Rise(feed, intro);
    Arms(feed, intro);
    Call(feed, intro, BossIntroPart::GauntletRight, a.rightShoulder.position, kCallId);
    Call(feed, intro, BossIntroPart::GauntletLeft, a.leftShoulder.position, kCallId + 8);
    if (a.socketsValid) {
        Puff(feed, intro, Kind::HandRight, a.rightHand.position, a.rightElbow.position, kPuffId);
        Puff(feed, intro, Kind::HandLeft, a.leftHand.position, a.leftElbow.position, kPuffId + kPuffWisps);
    }
    Lift(feed, intro);
    Seat(feed, intro);
    Step(feed, intro);
}

} // namespace Project_TD2_2::BossIntroSmokeDetail
