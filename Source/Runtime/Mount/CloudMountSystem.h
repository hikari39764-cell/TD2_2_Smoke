#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2 {

struct CloudScriptPath;

// 演出がプレイヤーを雲に乗せた結果：乗せた（もう乗っていた）・乗せられない状態なので次の tick にまた試す・
// プレイヤーに筋斗雲が無い。
enum class CloudScriptResult { Done, Retry, Missing };

namespace CloudMountSystem {

// 筋斗雲：入力を読み、乗る・降りるを切り替え、騎乗中の運動を運動学の移動として出す（規則は CloudMountRules）。
// プレイヤーの後に動く：PreFixedUpdate で乗る・降りるを決め、同じ tick の PlayerSystem の移動を止める／戻す。
void Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void PreFixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);
void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame);

// 演出から使う入口（演出の止め HoldForCinematic の間も使える。固定 tick の中で呼ぶ。tick は記録に出すだけ）。
// 雲を呼ぶ：プレイヤーはまだ乗らず、雲が flySeconds 秒（0 以下は項目どおり）で飛んで来て足元で待つ。playerObject に
// 筋斗雲と Player が無ければ false。もう呼んである・乗っている時は何もせず true。
// pour なら、雲は飛んで来ない：flySeconds 秒の間、プレイヤーの持つひょうたんの口から煙が流れ落ちて足元に溜まり、
// 終わりにかけて、足元（乗る所）で雲の本体が湧く。
// path があれば、飛んで来る道を演出が決める（無ければ、項目どおり後ろから）。
bool ScriptSummon(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle playerObject, float flySeconds, bool pour,
                  uint64_t tick, const CloudScriptPath* path = nullptr);
// プレイヤーを雲に乗せる：その場で Ride・騎乗にし、体の中心を lift m だけ liftSeconds 秒で持ち上げる（位置は跳ばない）。
// waitForScript の場面はここから使えるようになる。
CloudScriptResult ScriptMount(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle playerObject, float lift,
                              float liftSeconds, uint64_t tick);
// 雲を降ろす（第 3 段階の追跡戦で霧が尽きた）：乗っている・呼んでいる時は解除へ移す（自分で降りた時と同じ散り方。
// 降りた後の落下は受け止めない）。why は記録に出す訳。移したら true。
bool ScriptDismount(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle playerObject, const char* why,
                    uint64_t tick);

} // namespace CloudMountSystem
} // namespace Project_TD2_2
