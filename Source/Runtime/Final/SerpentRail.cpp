#include "SerpentRail.h"

#include <algorithm>
#include <cmath>

#include "../Common/VectorMath.h"
#include "SerpentMotion.h"

namespace Project_TD2_2::SerpentRail {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Cross;
using VectorMath::Difference;
using VectorMath::Dot;
using VectorMath::Normalize;
using VectorMath::Scale;

// プレイヤーにいちばん近い断面を、前の tick の所の前後これだけの中で探す (m。輪の反対側へ跳ばない)。
constexpr float kSearchMeters = 80.0f;
const Vec3 kUp{0.0f, 1.0f, 0.0f};

float Direction(const Serpent& serpent) { return static_cast<float>(serpent.chase.direction); }

} // namespace

Frame At(const Serpent& serpent, float arc) {
    const SerpentChaseRuntime& chase = serpent.chase;
    Frame frame;
    frame.forward = Scale(SerpentMotion::LoopTangent(chase, arc), Direction(serpent));
    // 右＝前 × 上（カメラの画面の右と同じ取り方）。道が真上・真下を向くことは無い（輪はなだらか）。
    frame.right = Normalize(Cross(frame.forward, kUp), {-1.0f, 0.0f, 0.0f});
    frame.center = SerpentMotion::LoopPoint(chase, arc);
    return frame;
}

void Locate(Serpent& serpent, const SerpentPlayerView& view) {
    SerpentChaseRuntime& chase = serpent.chase;
    if (view.player == nullptr || !view.riding || chase.loop.empty()) {
        chase.railKnown = false;
        return;
    }
    chase.playerArc = chase.railKnown
                          ? SerpentMotion::LoopNearestArcAround(chase, view.center, chase.playerArc, kSearchMeters)
                          : SerpentMotion::LoopNearestArc(chase, view.center);
    chase.railKnown = true;
    const Frame frame = At(serpent, chase.playerArc);
    const Vec3 offset = Difference(view.center, frame.center);
    chase.playerX = Dot(offset, frame.right);
    chase.playerY = offset.y;
}

} // namespace Project_TD2_2::SerpentRail
