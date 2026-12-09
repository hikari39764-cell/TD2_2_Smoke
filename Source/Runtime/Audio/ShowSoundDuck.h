#pragma once

#include <string_view>

namespace Project_TD2_2 {

// 演出の間、曲と環境の音を下げて、演出の音（演出の資産の音の提示トラック）を前に出す。下げる区間は演出の資産の
// イベント区間で決める（演出の作業場で動かせる）：
//   「Duck.Music:<dB>:<入りの秒>:<戻りの秒>」   曲の系統（Bgm。戦いの曲・空島の曲）の音量を下げる
//   「Duck.Ambient:<dB>:<入りの秒>:<戻りの秒>」 環境の音（AmbientSound。空島の風）を下げる
// 区間の頭の「入り」の秒で下がり切り、区間の終わりの「戻り」の秒で元へ戻る（dB で直線）。重なった区間は深い方を使う。
// 区間の途中で演出が飛ばされた・止まった時は、kReleaseDbPerSecond の速さで元へ戻す。
// 音の系統はゲーム全体で 1 つ。Apply はフレームに何か所から呼んでもよく、同じフレームの 2 回目からは前の求めと深い方を
// 取り、時間は進めない（いまは登場の演出の効果と、第 3 段階の演出 FinalPhaseShow）。
namespace ShowSoundDuck {

// 環境の音が音量に掛ける割合（0〜1）を入れる、ゲーム全体の値（Params）の名前。
inline constexpr const char* kAmbientVariable = "Audio.AmbientDuck";

// このフレームに下げたい量 (dB。0 以下)。
struct Request {
    float musicDb = 0.0f;
    float ambientDb = 0.0f;
};

// イベント区間 1 つを読み、演出の資産の時刻 t（秒）で掛かっていれば request へ入れる（深い方を取る）。名前が
// 「Duck.Music:」「Duck.Ambient:」で始まらなければ何もしない。
void Add(Request& request, std::string_view name, float startSeconds, float durationSeconds, float t);
// 描画のフレームごとに呼ぶ（演出の外でも呼ぶ。下げていた所から元へ戻す）。
void Apply(const Request& request);
// 下げていた曲の系統の音量を、すぐ元へ戻す（場面を離れる・Play を止める時。音の系統は Play をまたいで残るので、
// 演出の途中で止めた時に下がったままにしない）。
void Release();

} // namespace ShowSoundDuck
} // namespace Project_TD2_2
