#pragma once

#include <string_view>

#include "HIKARI/Project/WorldView.h"
#include "FinalPhaseComponent.h"

namespace Project_TD2_2 {

// 第 3 段階の演出（入りと締め）のレンズの効果：上下の黒帯、被写界深度（ピント送り）、動きのぼかしの強弱。
// ピントとぼかしは、演出の資産のイベント区間で決める：
//   Focus:<始めの距離 m>:<終わりの距離 m>:<強さ>  区間の間、距離を始め → 終わりへ寄せる。強さはぼけの倍率（0 で深い）
//   Blur:<シャッター角 度>:<長さの上限 画素>        区間の間、動きのぼかしをこの強さにする（振り回す所・衝撃）
//   Chase:<強さ>                                    区間の間、追い撮りのぶれ（背景だけが流れる）をこの強さにする。
//                                                   ここでは強さを寄せるだけで、効果は締めの演出（FinalChaseBlur）が出す
// 区間の無い所は、ピントの効果を引っ込め、動きのぼかしは既定の値にする。2 つの演出は同時には流れないので、出し元の
// 番号は同じものを使う。
namespace FinalPhaseLens {

// 資産のイベント区間の名前がレンズの物なら、状態へ足して true（規則の側が、資産を読む時に呼ぶ）。
bool AddClip(FinalLensState& lens, std::string_view name, float start, float length);
// 描画のフレームごと。seconds は演出の時刻、showing は演技の間か、unscaledSeconds はこのフレームの実時間。
void Submit(HIKARI::WorldView& world, const FinalLensSettings& settings, FinalLensState& lens, float seconds,
            bool showing, float unscaledSeconds);
// 入りの演出の項目（final*）からの設定。
FinalLensSettings SettingsOf(const FinalPhase& final);

} // namespace FinalPhaseLens
} // namespace Project_TD2_2
