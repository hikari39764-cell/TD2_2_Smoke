#pragma once

#include <cstdint>

#include "HIKARI/Project/FluidTypes.h"

namespace Project_TD2_2::FluidChannels {

// 流体の通り道（FluidView へ出す時の channels）。受ける域の側は、エフェクト資産の流体域の層の channel で決める。
// 場の霧（ArenaGroundFog）は Default、場の火（ArenaFireField）は Channel1 で受ける。
inline constexpr uint32_t kFog = HIKARI::kGameProjectFluidDefaultChannel;
inline constexpr uint32_t kFire = 1u << 1u;
// 筋斗雲（NimbusCloud）の域は Channel2 で受ける。コードからは何も送らない（体の障害物・技の力・注ぎ出す煙に
// 押されず、自分の源だけで形を保つ）。
// ボスの飛ぶ斬撃のエフェクトの域（BossSlashWave・BossSlashSmoke の Blade Domain）は Channel3 で受ける。場の霧・場の火へ
// 出す注入や力は届かない（残り煙で刃の形が崩れない・口の吸入が斬撃の霧を「吸った霧」に数えない）。届くのは、捕まえた
// 斬撃を飲み込む口の力（GourdAbsorbField::SubmitSwallow）だけ。
inline constexpr uint32_t kSlash = 1u << 3u;
// 登場の黒い煙：舞台の域（BossIntroSmoke の Intro Smoke Domain。コードからだけ煙を入れる）は Channel5、地を走る煙の域
// （BossIntroStreak。自分の源だけ）は Channel4 で受ける。
inline constexpr uint32_t kIntroSmoke = 1u << 5u;
inline constexpr uint32_t kIntroStreak = 1u << 4u;
// 第 3 段階の大蛇の体の煙の域（SerpentFluidStage・SerpentFluidBody）も Channel5 で受ける。届くのは SerpentFluid の注入と
// 押しだけ。登場の舞台の域は登場の間だけ闘技場にあり、大蛇のいる所（崖の外と空）には無いので、互いに届かない。
inline constexpr uint32_t kSerpentBody = kIntroSmoke;
// 範囲爆発の溜め：左手に付いて動く域（BossHandGatherMist／Fire の Gather Domain）も Channel4 で受け、掌へ渦を巻いて入る
// 細い注入（BossSmoke）だけが届く。通り道は使い切っているので、登場の地を走る煙と同じ道を使う（登場の間は溜めの域が
// 無く、戦いの間は登場の域が無いので、互いに届かない）。
inline constexpr uint32_t kHandGather = kIntroStreak;
// 登場の、刀の根元の細かい煙の域（BossIntroTipSmoke。剣先の寄りのカットの間だけ置く）と、手を握る拍の細かい煙の域
// （BossIntroFistSmoke）も Channel4 で受ける（その時、地を走る煙の域はもう止まっている。2 つの拍も重ならない）。
inline constexpr uint32_t kIntroTip = kIntroStreak;
// 第 3 段階の入りで筋斗雲を注ぐ所の域（NimbusPour）も Channel4 で受け、届くのは、ひょうたんの口から流す煙
// （CloudMountPour）だけ。筋斗雲の域とは別の道にする（同じ道だと、口の煙が雲の域にも入り、落ちない煙の塊が
// ひょうたんに付いて動く）。その時、ボスは崖の下で、登場の域も溜めの域も無いので、互いに届かない。
inline constexpr uint32_t kNimbusPour = kIntroStreak;
// 第 3 段階の大蛇の技の煙の域（SerpentMistField の域。プレイヤーに付いて動く。煙弾の尾・漏れる煙・口へ引かれる煙・
// ブレスの地面を這う煙）も Channel4 で受ける。場の霧（Default）と同じ道にすると、入れた黒い煙が場の白い霧の域
// （ArenaGroundFog）にも入って、白い霧として残る。島の上の戦いと追跡戦の間は、登場の域・溜めの域・筋斗雲を注ぐ所の
// 域が無い（注ぐのは、戦いの後で雲を呼ぶ拍だけ。その時は技の煙の域を止めている）。ひょうたんの吸い込みの力は、大蛇の
// 規則が開けている間（Gourd::serpentMistTicks）だけ、この道へも届く（吸った煙を数えるのも同じ）。
inline constexpr uint32_t kSerpentMist = kIntroStreak;
// ボスの胴の煙の域（BossBodySmoke の Body Domain）は Channel6 で受ける。届くのは、フェーズ 2 の襟と袖口の火の舌の
// 注入（BossBodyVisuals）だけ（場の霧・場の火・体の障害物・技の力に崩されない）。
inline constexpr uint32_t kBodyFire = 1u << 6u;
// 第 3 段階の島の上の戦いで、巻き付いた大蛇の輪の壁の煙の域（SerpentFluidWall の Wall Domain。島の真ん中に置いて動かない）
// は、斬撃と同じ Channel3 で受ける。第 3 段階の島にはボスの斬撃・刀の煙・霧の弾の域が無いので、届くのは SerpentFluid の
// 輪の壁の注入と押し（噛みつきの押しのけ・逆吸い）と、ひょうたんが霧を飲み込む口の力（壁の煙も口へ流れる）だけ。
// Channel6 は大蛇の頭の煙の域（SerpentHeadSmoke）も受けるので使わない（頭が輪に近づくと壁の煙が頭の域へ入る）。
inline constexpr uint32_t kSerpentWall = kSlash;
// 第 3 段階の大蛇の頭の煙の域（SerpentHeadSmoke の Head Domain。頭に付いて動く細かい域）は、ボスの胴の煙と同じ Channel6 で
// 受ける（第 3 段階の島には、ボスの胴の煙の域が無い）。届くのは SerpentFluid の、隙の間に頭の中へ灯す熱い煙と、頭への
// 命中の押しと光だけ。
inline constexpr uint32_t kSerpentHead = kBodyFire;
// 登場の目の炎の域（BossEyeFire。兜の前に付いて動く細かい域）は Channel7 で受ける。届くのは BossIntroSmoke の目の炎の
// 注入だけ。
inline constexpr uint32_t kEyeFire = 1u << 7u;
// プレイヤーの霧の体の域（PlayerBodyMist の Mist Domain。プレイヤーの足もとに付いて動く）も Channel7 で受ける。
// 届くのは PlayerLook の霧の頭と霧の手の注入だけ。目の炎の域は登場の間だけボスの兜の前にあり、プレイヤーの注入の届く
// 所に無いので、同じ道でも互いに届かない（通り道は Channel0〜7 の 8 本ですべて埋まっている）。
inline constexpr uint32_t kPlayerMist = kEyeFire;

} // namespace Project_TD2_2::FluidChannels
