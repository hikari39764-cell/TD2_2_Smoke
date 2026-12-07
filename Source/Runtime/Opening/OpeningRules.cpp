#include "OpeningRules.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/SequenceView.h"
#include "HIKARI/Project/VfxView.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossShowPlayback.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxPlayback.h"
#include "../Final/FinalPhaseLens.h"
#include "../Player/Player.h"
#include "../Player/PlayerLook.h"
#include "../Player/PlayerRules.h"
#include "OpeningTable.h"

namespace Project_TD2_2 {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 演出の間、プレイヤーの入力を止めておく長さ（毎 tick 入れ直す。入れた tick と、使う側の次の tick に届く）。
constexpr int kHoldTicks = 2;
// tick ごとに進める時計が、資産の時刻からこれより離れたら合わせ直す (秒)。
constexpr float kResyncSeconds = 2.0f / FixedTick::kPerSecond;

constexpr std::array<std::string_view, kOpeningCueCount> kCueNames{"Opening.FogEnd", "Opening.Punch", "Opening.Land",
                                                                   "Opening.Burst"};
constexpr std::string_view kPlayerClipPrefix = "PlayerAnim.";
constexpr std::string_view kSpeedPrefix = "Speed:";
// クリップの区間の名前の、流す範囲（@始め-終わり）と回数（*回数）の印。
constexpr char kRangeMark = '@';
constexpr char kRangeSplit = '-';
constexpr char kLoopMark = '*';
// 資産の結びの名前：舞台の物体・プレイヤーの模型・ゲームのカメラ（資産のバインディングの名前と同じにする）。
constexpr const char* kStageSlot = "Stage";
constexpr const char* kPlayerSlot = "Player";
constexpr const char* kCameraSlot = "Camera";
using Bindings = std::array<HIKARI::GameProjectSequenceBinding, 3>;

void Log(const HIKARI::FrameContext& frame, const Opening& opening, const char* what, const char* extra) {
    GameLog::InfoBounded<400>("Flow", "Opening%s tick=%llu beat=%s %s", what,
                              static_cast<unsigned long long>(frame.fixedTickIndex),
                              OpeningRules::BeatName(opening.state.beat), extra);
}

void Enter(const HIKARI::FrameContext& frame, Opening& opening, OpeningBeat beat) {
    opening.state.beat = beat;
    opening.state.frame = 0;
    Log(frame, opening, "Beat", "");
}

float Rate(const Opening& opening) { return BossShowPlayback::ClampRate(opening.playbackRate); }

void StopFog(HIKARI::WorldView& world, OpeningState& state) {
    if (state.fog.IsValid())
        (void)world.GetVfx().Stop(state.fog);
    state.fog = {};
}

// 始められない：警告を 1 度書き、もう始めない（演出の無い始まり）。
void Fail(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Opening& opening, const char* why) {
    GameLog::WarnBounded<256>("Flow", "[Opening] 開幕の演出を始められません（%s）。演出をせずに始めます", why);
    BossShowPlayback::Stop(world, opening.state.sequence);
    opening.state.sequence = {};
    StopFog(world, opening.state);
    Enter(frame, opening, OpeningBeat::Failed);
}

Player* FindPlayer(HIKARI::ObjectView* object) {
    Player* found = nullptr;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView view, Player& player) {
        if (found != nullptr)
            return;
        found = &player;
        if (object != nullptr)
            *object = view;
    });
    return found;
}

HIKARI::GameProjectObjectHandle HandleOf(const HIKARI::Entity& entity) {
    if (!entity.IsAlive())
        return {};
    const HIKARI::ObjectView object = HIKARI::Extend::ObjectOf(entity);
    return object.IsValid() ? object.GetHandle() : HIKARI::GameProjectObjectHandle{};
}

void AddBinding(Bindings& out, uint32_t& count, const char* slot, HIKARI::GameProjectObjectHandle object) {
    if (object.value == 0u || count >= out.size())
        return;
    HIKARI::GameProjectSequenceBinding& binding = out[count++];
    binding = {};
    std::strncpy(binding.slotName, slot, sizeof(binding.slotName) - 1);
    binding.object = object;
}

uint32_t Bind(const Opening& opening, const Player& player, const PlayerLook* look, Bindings& out) {
    uint32_t count = 0;
    AddBinding(out, count, kStageSlot, HandleOf(opening.stageObject));
    if (look != nullptr)
        AddBinding(out, count, kPlayerSlot, HandleOf(look->bodyObject));
    AddBinding(out, count, kCameraSlot, HandleOf(player.camera));
    return count;
}

float ParseFloat(std::string_view text, float fallback) {
    float value = fallback;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && std::isfinite(value) ? value : fallback;
}

// PlayerAnim. の後ろ：<クリップ>[@<始め>-<終わり>][*<回数>]。
void ParseClip(std::string_view body, std::string& clip, OpeningClipRange& range) {
    range = {};
    const size_t loop = body.find(kLoopMark);
    if (loop != std::string_view::npos) {
        int loops = 1;
        const std::string_view text = body.substr(loop + 1);
        (void)std::from_chars(text.data(), text.data() + text.size(), loops);
        range.loops = std::max(1, loops);
        body = body.substr(0, loop);
    }
    const size_t at = body.find(kRangeMark);
    if (at != std::string_view::npos) {
        const std::string_view text = body.substr(at + 1);
        const size_t split = text.find(kRangeSplit);
        range.from = VectorMath::Clamp01(ParseFloat(text.substr(0, split), 0.0f));
        range.to =
            split != std::string_view::npos ? VectorMath::Clamp01(ParseFloat(text.substr(split + 1), 1.0f)) : 1.0f;
        body = body.substr(0, at);
    }
    clip.assign(body.data(), body.size());
}

void ReadCues(HIKARI::WorldView& world, Opening& opening) {
    OpeningState& state = opening.state;
    state.cues.fill({});
    state.acted.fill(false);
    state.playerClips = {};
    state.clipRanges.fill({});
    state.speedClipCount = 0;
    state.lens.clips = {};
    std::array<HIKARI::GameProjectSequenceEventClip, HIKARI::kGameProjectSequenceMaximumEventClips> clips{};
    const uint32_t total =
        world.GetSequence().GetEventClips(state.sequence, clips.data(), static_cast<uint32_t>(clips.size()));
    const size_t count = std::min(static_cast<size_t>(total), clips.size());
    for (size_t k = 0; k < count; ++k) {
        const std::string_view name{clips[k].name};
        const float start = clips[k].startSeconds;
        const float length = std::max(0.0f, clips[k].durationSeconds);
        if (name.starts_with(kPlayerClipPrefix)) {
            FinalClipCues& out = state.playerClips;
            std::string clip;
            OpeningClipRange range;
            ParseClip(name.substr(kPlayerClipPrefix.size()), clip, range);
            if (out.count < out.items.size() && !clip.empty()) {
                state.clipRanges[out.count] = range;
                out.items[out.count++] = {std::move(clip), start, length};
            }
            continue;
        }
        if (name.starts_with(kSpeedPrefix)) {
            if (state.speedClipCount < state.speedClips.size())
                state.speedClips[state.speedClipCount++] = {
                    start, length, VectorMath::Clamp01(ParseFloat(name.substr(kSpeedPrefix.size()), 0.0f))};
            continue;
        }
        if (FinalPhaseLens::AddClip(state.lens, name, start, length))
            continue;
        for (size_t c = 0; c < kOpeningCueCount; ++c) {
            if (name == kCueNames[c] && state.cues[c].start < 0.0f)
                state.cues[c] = {start, length};
        }
    }
}

// プレイヤーの物体（当たりの体。演出の間は出てくる所に立ったまま）の足元。
Vec3 FeetOf(HIKARI::ObjectView playerObject, const OpeningState& state) {
    HIKARI::GameProjectTransform transform{};
    if (!playerObject.IsValid() || !playerObject.GetWorldTransform(transform))
        return OpeningTable::ToWorld(state, Vec3{0.0f, -state.feetDrop, 0.0f});
    return {transform.position.x, transform.position.y - state.feetDrop, transform.position.z};
}

void ActCue(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Opening& opening,
            HIKARI::ObjectView playerObject, OpeningCue cue) {
    OpeningState& state = opening.state;
    char extra[200]{};
    Vec3 at{};
    switch (cue) {
    case OpeningCue::FogEnd: StopFog(world, state); break;
    case OpeningCue::Land:
        at = FeetOf(playerObject, state);
        if (opening.landEffect.IsSet())
            (void)VfxPlayback::PlayOneShot(world, opening.landEffect, at);
        state.landPushPending = opening.landPush > 0.0f;
        break;
    default: break;
    }
    std::snprintf(extra, sizeof(extra), "cue=%s t=%.3f at=(%.2f,%.2f,%.2f)", kCueNames[static_cast<size_t>(cue)].data(),
                  static_cast<double>(state.ruleSeconds), static_cast<double>(at.x), static_cast<double>(at.y),
                  static_cast<double>(at.z));
    Log(frame, opening, "Cue", extra);
}

void ActCues(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Opening& opening,
             HIKARI::ObjectView playerObject) {
    OpeningState& state = opening.state;
    for (size_t c = 0; c < kOpeningCueCount; ++c) {
        const FinalCueTime& time = state.cues[c];
        if (state.acted[c] || time.start < 0.0f || state.ruleSeconds < time.start)
            continue;
        state.acted[c] = true;
        ActCue(world, frame, opening, playerObject, static_cast<OpeningCue>(c));
    }
}

void HoldPlayer(Player* player) {
    if (player == nullptr)
        return;
    PlayerRules::HoldForCinematic(*player, kHoldTicks);
    PlayerRules::ReleaseLock(*player);
}

void Trace(const HIKARI::FrameContext& frame, const Opening& opening) {
    const OpeningState& state = opening.state;
    if (opening.traceEveryFrames <= 0 || state.frame % opening.traceEveryFrames != 0)
        return;
    const HIKARI::GameProjectTransform pose = OpeningTable::PlayerAt(state, state.tickSeconds);
    GameLog::InfoBounded<320>("Flow", "OpeningTrace tick=%llu t=%.3f rule=%.3f player=(%.2f,%.2f,%.2f)",
                              static_cast<unsigned long long>(frame.fixedTickIndex),
                              static_cast<double>(state.tickSeconds), static_cast<double>(state.ruleSeconds),
                              static_cast<double>(pose.position.x), static_cast<double>(pose.position.y),
                              static_cast<double>(pose.position.z));
}

// 霧の塊：舞台の空間の決めた所と回りに、何にも付けずに出す（Opening.FogEnd・演出の終わりまで）。
void PlayFog(HIKARI::WorldView& world, Opening& opening) {
    OpeningState& state = opening.state;
    if (!opening.fogEffect.IsSet())
        return;
    const HIKARI::Vec3& euler = opening.fogEulerDegrees;
    const HIKARI::Quat local =
        HIKARI::Quat::Euler(euler.x * VectorMath::kRadiansPerDegree, euler.y * VectorMath::kRadiansPerDegree,
                            euler.z * VectorMath::kRadiansPerDegree);
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = VfxPlayback::Reference(opening.fogEffect);
    play.transform.position =
        OpeningTable::ToWorld(state, Vec3{opening.fogOffset.x, opening.fogOffset.y, opening.fogOffset.z});
    play.transform.rotation = OpeningTable::RotationToWorld(state, {local.x, local.y, local.z, local.w});
    play.transform.scale = {1.0f, 1.0f, 1.0f};
    play.loopMode = HIKARI::GameProjectVfxLoopMode::Loop;
    state.fog = world.GetVfx().Play(play);
    if (!state.fog.IsValid())
        GameLog::WarnBounded<160>("Flow", "[Opening] 霧の塊の効果を出せません");
}

void Start(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Opening& opening,
           HIKARI::ObjectView playerObject, Player& player) {
    OpeningState& state = opening.state;
    if (!OpeningTable::Load(world, opening)) {
        Fail(world, frame, opening, "動きの表");
        return;
    }
    if (!opening.sequence.IsSet()) {
        Fail(world, frame, opening, "演出の資産が空");
        return;
    }
    const HIKARI::ObjectView stage = HIKARI::Extend::ObjectOf(opening.stageObject);
    if (!opening.stageObject.IsAlive() || !stage.IsValid()) {
        Fail(world, frame, opening, "舞台の物体が無い");
        return;
    }
    HIKARI::GameProjectTransform body{};
    if (!playerObject.GetWorldTransform(body)) {
        Fail(world, frame, opening, "プレイヤーの位置が読めない");
        return;
    }
    // 舞台：プレイヤーの体の中心に、プレイヤーの向きで置き、その後は動かさない。
    state.stageOrigin = body.position;
    state.stageYaw = BossMath::YawOf(BossMath::FlatNormalize(PlayerRules::GetFacing(player)));
    HIKARI::GameProjectTransform stageTransform{};
    (void)stage.GetWorldTransform(stageTransform);
    stageTransform.position = state.stageOrigin;
    stageTransform.rotation = BossMath::YawRotation(state.stageYaw);
    (void)stage.SetWorldTransform(stageTransform);
    // 足元：模型の物体は足元が原点で、プレイヤーの物体からの局所の位置の下がりが、体の中心から足元まで。
    PlayerLook* look = ComponentLookup::GameOnObject<PlayerLook>(playerObject);
    state.feetDrop = 0.0f;
    if (look != nullptr && look->bodyObject.IsAlive()) {
        HIKARI::GameProjectTransform local{};
        const HIKARI::ObjectView model = HIKARI::Extend::ObjectOf(look->bodyObject);
        if (model.IsValid() && model.GetLocalTransform(local))
            state.feetDrop = std::max(0.0f, -local.position.y);
    }
    state.ruleSeconds = state.tickSeconds = state.showSeconds = 0.0f;
    state.sequenceSeen = -1.0f;
    state.sequenceStall = 0.0f;
    state.sequenceStalled = false;
    state.skipRequested = state.skipped = false;
    state.filmValid = false;
    state.settleClock = 0.0f;
    state.landPushPending = false;

    HIKARI::GameProjectSequencePlayOptions options = BossShowPlayback::PlayOptions(opening.playbackRate);
    Bindings bindings{};
    const uint32_t bound = Bind(opening, player, look, bindings);
    options.bindings = bound > 0u ? bindings.data() : nullptr;
    options.bindingCount = bound;
    state.sequence = world.GetSequence().Play(std::string_view(opening.sequence.guid), options);
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    if (!state.sequence.IsValid() || !world.GetSequence().GetSnapshot(state.sequence, snapshot)) {
        Fail(world, frame, opening, "演出の資産を流せない");
        return;
    }
    state.showTicks = BossShowPlayback::ShowTicks(snapshot.durationSeconds, options.playbackRate);
    ReadCues(world, opening);
    PlayFog(world, opening);
    Enter(frame, opening, OpeningBeat::Show);
    char extra[400]{};
    std::snprintf(extra, sizeof(extra),
                  "seconds=%.2f table=%.2f bound=%u clips=%zu speed=%zu origin=(%.2f,%.2f,%.2f) yaw=%.3f feet=%.3f "
                  "fog=%d",
                  static_cast<double>(snapshot.durationSeconds), static_cast<double>(OpeningTable::EndSeconds(state)),
                  bound, state.playerClips.count, state.speedClipCount, static_cast<double>(state.stageOrigin.x),
                  static_cast<double>(state.stageOrigin.y), static_cast<double>(state.stageOrigin.z),
                  static_cast<double>(state.stageYaw), static_cast<double>(state.feetDrop),
                  static_cast<int>(state.fog.IsValid()));
    Log(frame, opening, "Begin", extra);
    HoldPlayer(&player);
}

// 演技を終える：資産と霧の塊を止め、カメラを渡す段へ。
void Finish(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Opening& opening) {
    BossShowPlayback::Stop(world, opening.state.sequence);
    StopFog(world, opening.state);
    Enter(frame, opening, OpeningBeat::Settle);
}

void Skip(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Opening& opening) {
    OpeningState& state = opening.state;
    state.skipRequested = false;
    state.skipped = true;
    state.landPushPending = false;
    BossShowPlayback::Stop(world, state.sequence);
    StopFog(world, state);
    char extra[64]{};
    std::snprintf(extra, sizeof(extra), "t=%.3f", static_cast<double>(state.ruleSeconds));
    Log(frame, opening, "Skip", extra);
    Enter(frame, opening, OpeningBeat::Done);
    Log(frame, opening, "End", "skipped=1");
}

void StepShow(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Opening& opening,
              HIKARI::ObjectView playerObject, Player* player) {
    OpeningState& state = opening.state;
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    const bool read = world.GetSequence().GetSnapshot(state.sequence, snapshot);
    if (read)
        state.ruleSeconds = snapshot.timeSeconds;
    // 資産の時刻は描画のフレームごとにしか進まないので、tick ごとの動きは自分の時計で進め、離れたら合わせ直す。
    state.tickSeconds += frame.fixedDt * Rate(opening);
    if (read && std::fabs(state.tickSeconds - state.ruleSeconds) > kResyncSeconds)
        state.tickSeconds = state.ruleSeconds;
    ActCues(world, frame, opening, playerObject);
    HoldPlayer(player);
    Trace(frame, opening);
    const bool ended = !read || BossShowPlayback::ReachedEnd(snapshot) || state.frame >= state.showTicks;
    if (ended)
        Finish(world, frame, opening);
}

void StepOne(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Opening& opening) {
    OpeningState& state = opening.state;
    if (!state.pending)
        return;
    HIKARI::ObjectView playerObject{};
    Player* player = FindPlayer(&playerObject);
    switch (state.beat) {
    case OpeningBeat::None:
        state.skipRequested = false;
        // プレイヤーが整うまで待つ（その間も覆いは出ている）。
        if (player == nullptr) {
            Fail(world, frame, opening, "プレイヤーが無い");
            return;
        }
        if (player->initialized)
            Start(world, frame, opening, playerObject, *player);
        return;
    case OpeningBeat::Show:
        if (state.skipRequested && opening.skippable) {
            Skip(world, frame, opening);
            return;
        }
        state.skipRequested = false;
        ++state.frame;
        StepShow(world, frame, opening, playerObject, player);
        return;
    case OpeningBeat::Settle:
        ++state.frame;
        if (state.frame >= std::max(0, static_cast<int>(std::lround(opening.settleSeconds * FixedTick::kPerSecond)))) {
            Enter(frame, opening, OpeningBeat::Done);
            Log(frame, opening, "End", "skipped=0");
        }
        return;
    default: state.skipRequested = false; return;
    }
}

} // namespace

void OpeningRules::Step(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlayingFixed(frame))
        return;
    ComponentLookup::ForEachGame<Opening>(
        [&](HIKARI::ObjectView, Opening& opening) { StepOne(world, frame, opening); });
}

bool OpeningRules::Blocking() {
    bool blocking = false;
    ComponentLookup::ForEachGame<Opening>([&](HIKARI::ObjectView, Opening& opening) {
        const OpeningState& state = opening.state;
        blocking = blocking || (state.pending && (state.beat == OpeningBeat::None || state.beat == OpeningBeat::Show ||
                                                  state.beat == OpeningBeat::Settle));
    });
    return blocking;
}

const char* OpeningRules::BeatName(OpeningBeat beat) {
    switch (beat) {
    case OpeningBeat::None: return "None";
    case OpeningBeat::Show: return "Show";
    case OpeningBeat::Settle: return "Settle";
    case OpeningBeat::Done: return "Done";
    case OpeningBeat::Failed: return "Failed";
    }
    return "Unknown";
}

} // namespace Project_TD2_2
