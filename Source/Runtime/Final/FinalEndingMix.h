#pragma once

namespace Project_TD2_2 {

struct FinalEnding;

// 締めの音（FinalEnding.endingMixSound）：第 3 段階の入りの続き（雲を呼んで乗る）を流し始めた所から鳴らし、締めの
// 演出の終わりまで鳴らし続ける 1 本の音。2 つの演出の資産（続きと締め）にまたがるので、資産の音の提示トラックでは
// なく、コードで鳴らす。資産の止め・飛ばしには付いて行かないので、続き・締めを飛ばした時は止める。
// 音はゲーム全体で 1 本なので、ここも 1 つ。
namespace FinalEndingMix {

// 鳴らし始める（音が空なら何もしない）。鳴っている戦いの曲も消し始める（MusicFadeOut）。
void Begin(const FinalEnding& ending);
// seconds でゆっくり消して止める（0 以下ならすぐ止める）。鳴っていなければ何もしない。
void Stop(float seconds);
// 固定 tick ごとに呼ぶ（消している間だけ音量を下げる）。
void Step(float seconds);
// 鳴っているか（消している途中も含む）。
bool Playing();
// すぐ止める（場面を離れる）。
void Release();

} // namespace FinalEndingMix
} // namespace Project_TD2_2
