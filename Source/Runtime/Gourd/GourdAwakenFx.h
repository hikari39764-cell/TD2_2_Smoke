#pragma once

#include "HIKARI/Project/FrameContext.h"
#include "HIKARI/Project/WorldView.h"
#include "GourdComponent.h"
#include "GourdShotComponent.h"

namespace Project_TD2_2::GourdAwakenFx {

// 目覚めたひょうたんの全画面の効果（GourdAwaken）を、描画フレームごとに決めて送る：目覚めている間、ひょうたんが内から
// 灯る光と陽炎、溜めの間の口への寄りとすぼまる輪、撃った瞬間・目覚めた瞬間の広がる輪と閃きと流れ、命中した所から広がる
// 輪と、まわりの沈み。ひょうたんの模型には、効果が画素を見分けるための面の分類を付ける。口の位置が決まった後
// （GourdSystem の LateUpdate の後）に呼ぶ。
void Update(HIKARI::WorldView& world, HIKARI::ObjectView object, const Gourd& gourd, GourdShot& shot,
            const HIKARI::FrameContext& frame);

} // namespace Project_TD2_2::GourdAwakenFx
