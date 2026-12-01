#pragma once

#include <cstdint>

namespace Project_TD2_2 {

// ボスの物体を持ち主にして流体（FluidView）へ出す提出の番号の一覧。同じ持ち主の同じ番号の提出は後から出した方で
// 置き換わるので、同時に出るものどうしが重ならないよう、使う番号をここで見渡す。
// 1 つの域が 1 フレームに受けられるのは 32 件までなので、同じ時に流れる拍の件数の合計は 32 より下に保つ。
//
//   1396〜1517  登場の、鎧・手甲・兜・刀の根元の煙の拍と目の炎（BossIntroSmokeArmor・Sword）
//   1520〜1577  登場の、抜刀・握る拍・見得の霧・霧の晴らし（BossIntroSmokeSword・Stage）
//   1580〜1614  登場の序幕の煙の筋（BossIntroSmokePrologue）
//   1600〜1608  フェーズ 2 の火の舌（BossBodyVisuals）。序幕の筋の 1596〜1614 と重なるが、登場の間だけ出る序幕と、
//               フェーズ 2 の燃える胴の間だけ出る火の舌は、同時には出ない
//   1620〜1630  胴の骨に付いて行く煙（BossBodyVisuals）
//   1640〜1654  登場の細かい域の煙（刀の根元・握る拍）
//   1700〜1798  フェーズの変わり目の演出（BossPhaseShiftVisuals）。1760〜1761 は打ち退け・崩れの弾けと、柱を降りる火
//               の 1760〜1764 が重なる
namespace BossBodyFluidIds {

// 登場の煙：拍ごとの番号（+n は使う範囲）。
inline constexpr uint64_t kStreakId = 1396; // +0..5 煙、+6 場の霧の押し
inline constexpr uint64_t kWrapId = 1404;   // +0..3
inline constexpr uint64_t kRiseId = 1408;   // +0..5 煙、+6 柱の力
inline constexpr uint64_t kArmId = 1416;    // 右 +0..3、左 +4..7
inline constexpr uint64_t kPuffId = 1424;   // 右 +0..4、左 +5..9
// 右 +0..7、左 +8..15（+0..1 飛ぶ間の尾、+2..5 地を這う煙、+7 場の霧の押し）
inline constexpr uint64_t kCallId = 1436;
inline constexpr uint64_t kLiftId = 1452;  // +0..3
inline constexpr uint64_t kSeatId = 1456;  // +0..7 襟、+8..10 面頬、+11 押し、+12 場の霧の押し
inline constexpr uint64_t kStepId = 1470;  // +0..4 煙、+5 押し
inline constexpr uint64_t kSeepId = 1476;  // +0..5
inline constexpr uint64_t kBurstId = 1482; // +0..7 柱、+12 柱の力、+14 輪の押し、+15 場の霧の押し
inline constexpr uint64_t kTrailId = 1498; // +0..4
inline constexpr uint64_t kClearId = 1504; // +0..5
// +0..1 抜刀の柱の通り道、+2 抜刀の風、+3 地面の通り道、+4 鎧を起こす柱の通り道、+5 根元の突き上げ。剣先の寄りの
// 演出では、+0..3 を煙の広がる先を開ける球に使う（柱の通り道とは同時に出ない）。
inline constexpr uint64_t kWarmId = 1510;
inline constexpr uint64_t kEyeId = 1516;      // +0..1 目の炎
inline constexpr uint64_t kStreamerId = 1520; // +0..2 抜けた瞬間に根元から走る煙の筋
inline constexpr uint64_t kTipWarmId = 1526;  // +0..1 割れ目の上を温める球
inline constexpr uint64_t kGatherId = 1530;   // +0..3 煙、+4..6 引き寄せる力、+7 持ち上げる力
// +0..7 壁、+8..9 地面、+10..11 脇の渦の力、+12..13 地面を前へ押す力、+14 後ろの壁を持ち上げる力、+15..17 霧の立つ
// 所を温める球
inline constexpr uint64_t kBackdropId = 1540;
// +0..5 外へ流す力、+6 煙の押し、+7 場の霧の押し、+8..11 周りを薄める所、+12 真ん中を薄める所
inline constexpr uint64_t kDisperseId = 1560;
inline constexpr uint64_t kTipWindId = 1574; // +0 根元の低い風、+1 舞台じゅうの風、+2 湧き出し
// 序幕の煙：+0..14 煙の筋（所の席 ×3）、+16..20 所ごとの輪を回す力、+24..28 場の霧の押し、+30..34 所ごとの尾を薄める所
inline constexpr uint64_t kAmbientId = 1580;
inline constexpr uint64_t kTipFineId = 1640;   // +0..7 刀の根元の細かい域へ入れる煙
inline constexpr uint64_t kFistSmokeId = 1650; // +0..3 指の間、+4 拍の終わりに薄める所

// 胴の煙の域へ入れる、フェーズ 2 の火の舌：襟の右 2 本・左 2 本（+0..3）、右・左の袖口（+4..5）、腰の周りの 3
// 本（+6..8）。
inline constexpr uint64_t kFireTongueBase = 1600;
// 胴の煙の域へ入れる、骨に付いて行く煙：背骨 3 つ、両腕 2 本 × 上腕 2 つ・前腕 2 つ（+0..10）。
inline constexpr uint64_t kBoneSmokeBase = 1620;

// フェーズの変わり目の演出（BossPhaseShiftVisuals）。
inline constexpr uint64_t kLeakBase = 1700;      // +0..5 継ぎ目から漏れる煙
inline constexpr uint64_t kFistId = 1720;        // 拳の火
inline constexpr uint64_t kSpreadBase = 1722;    // +0..4 腕を伝う火
inline constexpr uint64_t kBladeFireBase = 1730; // +0..5 刀身の火
inline constexpr uint64_t kFogPushBase = 1740;   // +0..7 一閃が場の霧を押す力
inline constexpr uint64_t kQuenchBase = 1750;    // +0..8 飛ばした時に吸い消す所
inline constexpr uint64_t kHitBurstId = 1760;    // 打ち退けの弾け
inline constexpr uint64_t kFallBurstId = 1761;   // 崩れ落ちる弾け
inline constexpr uint64_t kColumnBase = 1760;    // +0..4 柱を降りる火
inline constexpr uint64_t kWallBase = 1770;      // +0..15 火の壁
inline constexpr uint64_t kFlareBase = 1796;     // +0 胸、+1 腰、+2 外へ膨らませる 1 回の押し

} // namespace BossBodyFluidIds
} // namespace Project_TD2_2
