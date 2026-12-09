#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// メニューの効果音（選ぶ・決定）。場面に 1 つ置くと、タイトルのボタン・設定画面・順位表がこれを読んで鳴らす
// （UiSound::Play）。無い場面では何も鳴らない。
struct UiSounds : HIKARI::Component {
    HIKARI_COMPONENT(UiSounds, "UI の音")
    NOTE(
        "メニューで選んでいる項目が動いた時に「選ぶ音」、押した・値を変えた時に「決定の音」、戻った・閉じた時に「戻る音」を鳴らします。"
        "場面に 1 つ置きます。音が空なら鳴らしません。音量は設定画面の音量（全体）も効きます。")
    FIELD(HIKARI::Sound, selectSound, {}, "選ぶ音（上下・マウスで選んでいる項目が動いた時。空なら鳴らさない）",
          HIKARI::Group("選ぶ"))
    FIELD(float, selectVolume, 1.0f, "選ぶ音の大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, submitSound, {}, "決定の音（押した・戻った・値を変えた時。空なら鳴らさない）",
          HIKARI::Group("決定"))
    FIELD(float, submitVolume, 1.0f, "決定の音の大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, cancelSound, {}, "戻る音（戻る・閉じる・取り消し。空なら決定の音）", HIKARI::Group("戻る"))
    FIELD(float, cancelVolume, 1.0f, "戻る音の大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
};

namespace UiSound {
// 場面の UiSounds の選ぶ音を鳴らす（無い・空なら何もしない）。
void Select();
// 場面の UiSounds の決定の音を鳴らす（無い・空なら何もしない）。
void Submit();
// 場面の UiSounds の戻る音を鳴らす（空なら決定の音。無いなら何もしない）。
void Cancel();
} // namespace UiSound

} // namespace Project_TD2_2
