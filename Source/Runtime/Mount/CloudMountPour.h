#pragma once

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/WorldView.h"
#include "CloudMountComponent.h"

// 演出が、ひょうたんから筋斗雲を注ぎ出す間の見た目（CloudMount の節「演出から使う」の「注ぐ」の項目）。プレイヤーが
// 手に持ったひょうたんの口から、重い煙を細く流す（FluidChannels::kNimbusPour）。煙は、注ぎ始めに足元の地面へ置いた域
// （pourEffect）の中で、地面へ落ち、這って足元へ集まり、雲の形に盛り上がる。筋斗雲の本体は、始めから足元（乗る所）に
// 置いたまま、煙の山が出来てから、その中に湧かせる。ひょうたんと一緒に動くのは、口から出る煙の出どころだけ。
// 始めるのは CloudMountSystem::ScriptSummon の pour。
namespace Project_TD2_2::CloudMountPour {

// 注ぎ始め（雲を呼んだフレームに 1 度）。
void Begin(CloudMount& mount);
// 注ぐ長さ（秒）。この終わりに、筋斗雲の本体が湧き切る。
float AppearSeconds(const CloudMount& mount);
// フレームに 1 度（雲の根を決める前）。owner は煙の送り手（プレイヤーの物体）、feet は足元の地面、heading は雲の
// 向き（域を雲と同じ向きに置き、煙の山と雲の形を重ねる）。注ぐ所の域を置き、口から煙を流す。
void Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, CloudMount& mount, HIKARI::GameProjectFloat3 feet,
          HIKARI::GameProjectQuaternion heading, float dt);
// 筋斗雲の本体の量（0〜1）：注いでいる間は、煙の山が出来るまで 0 のまま、注ぎ終わりに向けて湧き切る。
float Amount(const CloudMount& mount);
// 雲の根：ふだんの所 root を、乗るまでの間だけ上げた位置（pourRise）。
HIKARI::GameProjectFloat3 Root(const CloudMount& mount, HIKARI::GameProjectFloat3 root);

} // namespace Project_TD2_2::CloudMountPour
