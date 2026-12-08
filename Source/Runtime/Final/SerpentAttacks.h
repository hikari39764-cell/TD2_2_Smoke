#pragma once

#include "SerpentComponent.h"
#include "SerpentPlayerView.h"

namespace Project_TD2_2 {

// 追跡戦の大蛇の攻撃。どれも「攻撃を出した時のプレイヤーの所と、飛んでいた向き」の枠（SerpentStrikeFrame）に置く。
// 雷：枠の断面を縦か横に横切る長い線。予兆の間は「落ちる時刻にプレイヤーがいる前後の所」に見えていて、落ちた tick
//     に、線から boltHalfWidth・boltHalfHeight の中にいれば当たる。左右・上下は枠のまま動かないので、縦の雷は横へ、
//     横の雷は上下へ動けば外れる（速さを変えるだけでは外れない）。
//     幕（何列かを同時に塞ぐ）・横の雷・続けて来る幕・縦横の同時・プレイヤーの所を追う雷を、追い上げの割合で選ぶ。
// 霧の塊：大蛇から吐かれて、プレイヤーの飛ぶ線の横の列ですれ違う。吸えば霧が増えて大蛇へ近づき、吸わずに当たれば
//     小さな痛手。
// どれも雲からは落とさない。間合いと選び方は SerpentComponent の項目。
namespace SerpentAttacks {

// 攻撃の途中を消す（追跡戦の始めと、追い付いた時）。出ている雷と霧の塊も消す。
void Reset(Serpent& serpent);
// 追い付いた時：大蛇の頭へ、空から雷を続けて落とす（見た目だけ。当たりは無い）。
void StrikeHead(Serpent& serpent, uint64_t tick);
// 1 tick：出ている雷と霧の塊を進め、追う段で間合いが来ていれば次の攻撃を出す。
void Step(Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick);
// 演出の雷（見た目だけ。当たりは無い）：charge 秒の予兆の後、origin から target へ落ちる（世界。両端は動かさない）。
// radius は落ちる所で弾ける放電の大きさ (m)。雷の枠が空いていなければ出さずに false。
bool AddShowBolt(Serpent& serpent, HIKARI::GameProjectFloat3 origin, HIKARI::GameProjectFloat3 target, float radius,
                 float charge, uint64_t tick);
// 番号 serial の雷を、雲の中で光るだけの雷にする（落ちる所の閃光・揺れを出さない）。
void MarkQuiet(Serpent& serpent, uint32_t serial);
// ひょうたんの吸い込みの扇の中か（口からの距離と水平の方角。霧の塊の捕まえ方）。
bool InCatchFan(const Serpent& serpent, const Gourd& gourd, HIKARI::GameProjectFloat3 position);
// 演出の間の 1 tick：出ている雷と溜めの光だけを進める（新しい攻撃は出さない）。
void StepShow(Serpent& serpent, float dt, uint64_t tick);

} // namespace SerpentAttacks
} // namespace Project_TD2_2
