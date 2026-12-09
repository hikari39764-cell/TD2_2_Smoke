#pragma once

#include <cstdint>
#include <string>

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 場面の環境の音（空島の風など）。場面の始めに音量 0 から上げて繰り返し流し、戦いの勝ち負けが決まったら消す。曲
// （BattleMusic）とは別に、効果音の系統で鳴る（設定画面の音量（全体）が効く）。戦場の場面に 1 つ置く（どの物体に
// 付けてもよい）。
struct AmbientSound : HIKARI::Component {
    HIKARI_COMPONENT(AmbientSound, "環境の音")
    NOTE("繰り返し流す音は、資産のパス（Assets/ から）で選びます（繰り返しで流すため）。音の頭と尻がつながるように"
         "作った音を使ってください。")
    FIELD(std::string, soundPath, "Assets/Audio/amb_sky_island_wind.wav", "繰り返し流す音（Assets/ からのパス）",
          HIKARI::Group("音"))
    FIELD(float, volume, 1.0f, "音量（1 は音の資産のまま）", HIKARI::Range(0.0f, 2.0f), HIKARI::Step(0.05f))
    FIELD(float, fadeInSeconds, 3.0f, "場面の始めに上がりきるまで (秒)", HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f),
          HIKARI::Group("移り方"))
    FIELD(float, endFadeSeconds, 3.0f, "勝ち・負けが決まってから消えきるまで (秒)", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Step(0.1f))

    void OnStart() override;
    void Update(float dt) override;
    void OnDestroy() override;

    // 動いている間の状態（保存しない）。
    uint64_t playback = 0;  // 鳴らしている音（エンジンの再生の番号。0 は鳴らしていない）
    float level = 0.0f;     // いまの音量の割合（0〜1。volume を掛けて出す）
    bool ending = false;    // 勝ち負けが決まって消している
    int staleState = -1;    // 場面の始めに残っていた Fight.State（前の場面の値。-1 は無し）
    bool fightSeen = false; // この場面の戦いの流れが値を出した
};

} // namespace Project_TD2_2
