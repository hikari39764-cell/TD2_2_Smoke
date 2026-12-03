#include "BossShowPlayback.h"

#include <algorithm>
#include <cmath>

#include "BossMath.h"
#include "../Common/FixedTick.h"

namespace Project_TD2_2::BossShowPlayback {
namespace {

using namespace BossMath;

constexpr float kMinRate = 0.01f;
constexpr float kMaxRate = 8.0f;
// 資産を流す時の優先度（ほかの演出より勝つ）。
constexpr int32_t kSequencePriority = 10;
// 資産の長さに足す余り (秒)。
constexpr float kShowMarginSeconds = 3.0f;
// 資産の時刻が長さのこの秒手前まで来たら、終わりに着いたとみなす。
constexpr float kShowEndLead = 0.1f;

} // namespace

float ClampRate(float rate) { return std::clamp(rate, kMinRate, kMaxRate); }

HIKARI::GameProjectSequencePlayOptions PlayOptions(float playbackRate) {
    HIKARI::GameProjectSequencePlayOptions options{};
    options.playbackRate = ClampRate(playbackRate);
    options.priority = kSequencePriority;
    options.holdAtEnd = 1u;
    return options;
}

int ShowTicks(float durationSeconds, float playbackRate) {
    return std::max(
        1, static_cast<int>(std::ceil((durationSeconds + kShowMarginSeconds) * FixedTick::kPerSecond / playbackRate)));
}

bool ReachedEnd(const HIKARI::GameProjectSequencePlaybackSnapshot& snapshot) {
    return snapshot.state == HIKARI::GameProjectSequencePlaybackState::Stopped ||
           snapshot.timeSeconds >= snapshot.durationSeconds - kShowEndLead;
}

void Stop(HIKARI::WorldView& world, HIKARI::GameProjectSequencePlaybackHandle handle) {
    if (handle.IsValid() && world.GetSequence().IsActive(handle))
        world.GetSequence().Stop(handle);
}

HIKARI::GameProjectTransform StageTransform(const Boss& boss, HIKARI::GameProjectFloat3 origin, float yaw) {
    HIKARI::GameProjectTransform transform{};
    transform.position = Add(origin, Vec3{0.0f, boss.bodyHalfHeight, 0.0f});
    transform.rotation = YawRotation(yaw);
    transform.scale = {1.0f, 1.0f, 1.0f};
    return transform;
}

} // namespace Project_TD2_2::BossShowPlayback
