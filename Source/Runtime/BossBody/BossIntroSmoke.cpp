#include "BossIntroSmoke.h"

#include <algorithm>

#include "BossIntroActor.h"
#include "BossIntroSmokeCues.h"
#include "BossIntroSmokeDetail.h"
#include "BossIntroSmokeShape.h"
#include "../Boss/BossVfx.h"

namespace Project_TD2_2 {
namespace {

using namespace BossBodyMath;
using namespace BossIntroSmokeCues;
using namespace BossIntroSmokeDetail;
using namespace BossIntroSmokeShape;
using BossBodyFluidIds::kClearId;

} // namespace

void BossIntroSmoke::Render(HIKARI::WorldView& world, HIKARI::ObjectView object, Boss& boss, const BossBody& body,
                            BossIntro& intro, float seconds) {
    BossIntroState& state = intro.state;
    if (!intro.introSmokeEffect.IsSet())
        return;
    // 煙の点の行き先（演技の時刻から決める：時間が止まっている間は動かない）。
    const float clock = std::max(0.0f, state.showSeconds) * BossIntroSmokeFeed::kWispRate;
    const Feed feed{world, object.GetHandle(), clock};
    Streak(world, feed, intro, seconds);
    EyeFire(world, feed, intro);
    TipDomain(world, intro);
    FistSmoke(world, feed, intro, seconds);
    const HIKARI::GameProjectTransform placed = BossVfx::Placed(state.origin, 1.0f, YawRotation(state.yaw));
    // 序幕の霧の点は、演技の前から進む時計で、ゆっくり巡らせる。
    const Feed ambient{world, object.GetHandle(), state.ambientClock * kAmbientWispRate};
    if (state.phase == BossIntroPhase::Scattered) {
        // 演技の前（プレイヤーを待つ間）：部品の周りに黒い霧を溜めておく（最初のカットが始まる時には、
        // もう漂っている）。
        // 舞台の向きが決まる（プレイヤーが見えた tick）までは、域を置かない。
        if (!state.faced && boss.tick <= kAmbientWaitTicks)
            return;
        state.ambientClock += std::max(0.0f, seconds);
        BossVfx::StartOrSend(world, state.smokeHandle, VfxPlayback::Reference(intro.introSmokeEffect), placed, {});
        Ambient(ambient, intro);
        return;
    }
    if (state.phase != BossIntroPhase::Show || state.skipped) {
        // 演技の後：残った煙を消し切ってから域を止める。飛ばした時はすぐ止める（戦いに残さない）。
        if (!state.smokeHandle.IsValid())
            return;
        state.smokeLinger += std::max(0.0f, seconds);
        if (state.skipped || state.smokeLinger >= intro.introSmokeLingerSeconds) {
            BossVfx::StopHandle(world, state.smokeHandle);
            return;
        }
        BossVfx::StartOrSend(world, state.smokeHandle, VfxPlayback::Reference(intro.introSmokeEffect), placed, {});
        // ゲームのカメラへ渡す間：外へ流し続けながら、初めは弱く、だんだん強く消す（カメラが引いて行く間に晴れて行き、
        // 域を止める時には、何も残っていない）。
        const float gone = state.smokeLinger / std::max(kTiny, intro.introSmokeLingerSeconds);
        DisperseFlow(feed, intro, 1.0f - gone);
        Clear(feed, intro, intro.introClearAbsorption * gone * (1.0f + kLingerClearGain * gone));
        return;
    }
    state.smokeLinger = 0.0f;
    BossVfx::StartOrSend(world, state.smokeHandle, VfxPlayback::Reference(intro.introSmokeEffect), placed, {});
    state.ambientClock += std::max(0.0f, seconds);
    Ambient(ambient, intro);
    const BossIntroActorState& a = state.actor;
    ArmorCues(feed, intro);
    Seep(feed, intro);
    Gather(feed, intro);
    Draw(feed, boss, body, intro);
    Backdrop(feed, intro);
    Disperse(feed, intro);
    float duration = 0.0f;
    if (CueLocal(state, Kind::SmokeClear, duration) >= 0.0f)
        Clear(feed, intro, intro.introClearAbsorption);
    // 鎧が起きた後、抜刀の柱が立っている間のほかは、体の周りに漂う薄い煙を消し続ける。鎧が起きる前（序幕）は消さない：
    // 部品の周りに溜めている霧まで消してしまう。
    else if (a.socketsValid && Passed(state, Kind::SmokeRise) && CueLocal(state, Kind::SwordOut, duration) < 0.0f)
        feed.Absorb(kClearId, Lerp(a.chest.position, a.head.position, kHazeHead), kHazeRadius, kHazeRate);
}

float BossIntroSmoke::BodyAmount(const BossIntro& intro) {
    const BossIntroState& state = intro.state;
    if (state.phase != BossIntroPhase::Show)
        return 1.0f;
    for (int k = 0; k < state.cueCount; ++k) {
        const BossIntroCue& cue = state.cues[static_cast<size_t>(k)];
        // 拍の名前を見分ける前（演技の最初の 1 フレーム）は、まだ出さない。
        if (cue.kind == Kind::Unread)
            return 0.0f;
        if (cue.kind != Kind::SmokeRise)
            continue;
        if (!cue.entered)
            return 0.0f;
        if (cue.left)
            return 1.0f;
        return Smooth((state.showSeconds - cue.clip.startSeconds) / std::max(kTiny, cue.clip.durationSeconds));
    }
    return 1.0f;
}

HIKARI::GameProjectFloat3 BossIntroSmoke::FeetWorld(const BossIntro& intro) {
    const BossIntroState& state = intro.state;
    if (!state.actor.socketsValid)
        return state.origin;
    return {state.actor.hips.position.x, state.origin.y, state.actor.hips.position.z};
}

HIKARI::GameProjectFloat3 BossIntroSmoke::SwordEntryWorld(const BossIntro& intro) {
    return BossIntroActor::SwordEntry(intro);
}

} // namespace Project_TD2_2
