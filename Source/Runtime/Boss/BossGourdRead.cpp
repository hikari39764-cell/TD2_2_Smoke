#include "BossGourdRead.h"

#include <algorithm>
#include <cmath>

#include "BossFrame.h"
#include "BossMath.h"
#include "BossMoveTable.h"
#include "BossObserver.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {

using namespace BossMath;

void BossGourdRead::LeanSlash(const BossFrame& frame, BossWave& wave) {
    const Boss& boss = frame.boss;
    if (!boss.gourdReadEnabled || !boss.gourdLeanEnabled || frame.player == nullptr || !boss.watch.present)
        return;
    // 横の剣気だけ（三日月の幅の向きが水平に近い）。縦・袈裟は寄せない。
    constexpr float kMaxHorizontalSlashTilt = 0.5f;
    if (std::abs(wave.across.y) > kMaxHorizontalSlashTilt)
        return;
    int counts[4]{};
    const int rolls = BossObserver::CountRecentRolls(boss.watch, std::max(1, boss.gourdLeanRolls), counts);
    if (rolls < std::max(1, boss.gourdLeanMinRolls))
        return;
    const float left =
        static_cast<float>(counts[static_cast<int>(BossRollDirection::Left)]) * 100.0f / static_cast<float>(rolls);
    const float right =
        static_cast<float>(counts[static_cast<int>(BossRollDirection::Right)]) * 100.0f / static_cast<float>(rolls);
    // ボスから見た右（向き d の右は (−d.z, 0, d.x)。BossObserver のローリングの左右と同じ決め方）。
    const float side = right >= boss.gourdLeanAtLeastPercent && right >= left ? 1.0f
                       : left >= boss.gourdLeanAtLeastPercent                 ? -1.0f
                                                                              : 0.0f;
    if (side == 0.0f)
        return;
    const float distance = std::max(1.0f, FlatLength(Sub(frame.playerCenter, wave.position)));
    const float angle = std::min(std::atan2(std::max(0.0f, boss.gourdLeanMeters), distance),
                                 boss.gourdLeanMaxDegrees * kRadiansPerDegree) *
                        side;
    const float c = std::cos(angle);
    const float n = std::sin(angle);
    // 水平に angle だけ回す（向きと幅の向きを同じだけ回す。上下の成分はそのまま）。
    auto turn = [&](Vec3 v) { return Vec3{v.x * c - v.z * n, v.y, v.z * c + v.x * n}; };
    wave.direction = turn(wave.direction);
    wave.across = turn(wave.across);
    GameLog::InfoBounded<192>("Boss", "GourdLean tick=%llu move=%d side=%s degrees=%.1f rolls=%d left=%d right=%d",
                              static_cast<unsigned long long>(boss.tick), wave.move, side > 0.0f ? "right" : "left",
                              static_cast<double>(angle / kRadiansPerDegree), rolls,
                              counts[static_cast<int>(BossRollDirection::Left)],
                              counts[static_cast<int>(BossRollDirection::Right)]);
}

} // namespace Project_TD2_2
