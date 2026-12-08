#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"
#include "SerpentComponent.h"

namespace Project_TD2_2 {

// 大蛇の段階の切り替えと、固定 tick の進め方。演出（FinalPhaseRules）が拍で段階を切り替え、見た目は state を読む。
class SerpentRules final {
public:
    // 舞台（崖の縁の足元と向き。+Z が場の内）を覚える。決まった道筋はこの空間で書く。
    static void SetStage(Serpent& serpent, HIKARI::GameProjectFloat3 origin, float yaw);
    // 段階を切り替える 3 つの tick は記録に出すだけ（呼ぶ側の tick。ボスの処理から呼ぶと、大蛇の数える tick は
    // まだ 1 つ前なので）。
    // 崖の下から現れる：決まった道筋の表を読み、頭を表の始めに置いて、たどり始める。
    static void BeginScripted(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick);
    // 吠える（roarSeconds を 0 から数え始める）。
    static void Roar(Serpent& serpent, uint64_t tick);
    // にらむ（glareSeconds を 0 から数え始める。目だけが強く光る）。
    static void Glare(Serpent& serpent, uint64_t tick);
    // 入りの演出で、回っている間に体から雷を落とす（showBoltSeconds を 0 から数え始める）。
    static void ShowBolt(Serpent& serpent, uint64_t tick);
    // 追跡戦の動きへ切り替える（位置・向き・速さは今のまま続ける）。jumpSeconds が 0 以上なら、先に決まった道筋を
    // その秒まで一度に進める（演出を飛ばした時）。まだ現れていなければ、現れさせてから（秒が負なら表の終わりまで）。
    static void BeginChase(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick, float jumpSeconds);
    // 島の上の戦いへ切り替える（位置・向き・速さは今のまま続ける。外周へは自分で戻る）。jumpSeconds が 0 以上なら、先に
    // 決まった道筋をその秒まで一度に進める（演出を飛ばした時）。まだ現れていなければ、現れさせてから（秒が負なら表の
    // 終わりまで）。
    static void BeginArena(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick, float jumpSeconds);
    // 吸い込みの場所を先に知らせる（始める 1〜2 秒前。動きは変えない）：見た目が、流体の域を出して煙を満たしておく。
    static void PrepareAbsorb(Serpent& serpent, HIKARI::GameProjectFloat3 mouth, HIKARI::GameProjectFloat3 axis,
                              uint64_t tick);
    // ひょうたんへ吸い込まれる動きへ切り替える（締めの演出）：mouth は口の位置、axis は口から外へ向く向き（世界）。
    // 今の体の線から始める。出ている攻撃は消す。現れていない時は何もしない。
    static void BeginAbsorb(Serpent& serpent, HIKARI::GameProjectFloat3 mouth, HIKARI::GameProjectFloat3 axis,
                            uint64_t tick);
    // 締めの演出：吸い込みの前、頭を演出が決めた所で動かす段へ切り替える（位置・向き・速さ・体の長さは今のまま続ける）。
    // 出ている攻撃は消す。現れていない・吸い込まれている時は何もしない。
    static void BeginStaged(Serpent& serpent, uint64_t tick);
    // …その段の 1 tick：頭を position へ置き、velocity（m/秒）を進む向きと速さにする（世界。大蛇の tick より前に呼ぶ）。
    static void StepStaged(Serpent& serpent, HIKARI::GameProjectFloat3 position, HIKARI::GameProjectFloat3 velocity,
                           float dt);
    // 締めの演出を飛ばした時：大蛇をその場で消す（雷・体の煙・吸い込みの域も止まる）。
    static void Vanish(Serpent& serpent, uint64_t tick);
    // 演出の資産の時刻（Final.Erupt からの秒）と流す速さを渡す（演出が流れている間、毎 tick）。
    static void SyncScriptClock(Serpent& serpent, float seconds, float rate);
    static const char* ModeName(SerpentMode mode);
};

// 場面の大蛇を固定 tick ごとに進める（ボスの後）。
namespace SerpentSystem {

void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

} // namespace SerpentSystem
} // namespace Project_TD2_2
