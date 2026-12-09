#pragma once

namespace Project_TD2_2 {

// 鳴っている曲（戦いの曲・空島の曲）を、曲の系統（Bgm）の音量を下げてゆっくり消し、消えきったら止めて音量を元へ戻す。
// エンジンの StopMusic は、次の曲が無いと消える長さを渡してもすぐ止まるので、系統の音量で消す。
// 締めの演出（FinalEndingRules）が、演出の音（演出の資産の音の提示トラック）に曲を重ねないために使う。音の系統は
// ゲーム全体で 1 つなので、ここも 1 つ。
namespace MusicFadeOut {

// 消し始める（seconds が 0 以下なら、すぐ止める）。消している途中なら、今の所から seconds で消し直す。
void Begin(float seconds);
// 固定 tick ごとに呼ぶ（消している間だけ音量を下げる。消えきったら止めて音量を戻す）。
void Step(float seconds);
// 消している途中なら、すぐ止めて音量を戻す（飛ばした・演出をやめた）。
void Finish();
// 消している途中なら、曲は止めずに音量だけ戻す（場面を離れる。曲は場面の側が止める）。
void Release();

} // namespace MusicFadeOut
} // namespace Project_TD2_2
