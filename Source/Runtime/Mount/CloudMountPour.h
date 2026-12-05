#pragma once

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/WorldView.h"
#include "CloudMountComponent.h"

// 演出が、ひょうたんから筋斗雲を注ぎ出す間の見た目（CloudMount の節「演出から使う」の「注ぐ」の項目）。雲は遠くから
// 飛んで来ずに、プレイヤーが手に持ったひょうたんの口の先の地面で少しずつ湧き、湧き切る手前から足元へ寄る。口からは、
// 雲の域（FluidChannels::kNimbus）へ細い霧を流し続ける。始めるのは CloudMountSystem::ScriptSummon の pour。
namespace Project_TD2_2::CloudMountPour {

// 注ぎ始め（雲が見え始めるフレームに 1 度）。
void Begin(CloudMount& mount);
// 雲が湧き切るまでの秒。
float AppearSeconds(const CloudMount& mount);
// フレームに 1 度（雲の根を決める前）。owner は霧の送り手（プレイヤーの物体）、feet は雲の根のふだんの所（足元）。
// 湧く所と、足元へ寄せた割合を進め、口から霧を流す。
void Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, CloudMount& mount, HIKARI::GameProjectFloat3 feet,
          float dt);
// 雲の量（0〜1）：注いでいる間は、湧き始めをゆるめた値（始めは口からの霧だけが見え、だんだん濃くなる）。
float Amount(const CloudMount& mount);
// 雲の根：ふだんの所 root を、注いでいる間だけ湧く所へ寄せた位置。
HIKARI::GameProjectFloat3 Root(const CloudMount& mount, HIKARI::GameProjectFloat3 root);

} // namespace Project_TD2_2::CloudMountPour
