#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 戦いの効果音。場面に 1 つ置くと、プレイヤー・ヒョウタンのコードが GameSound::Play で、この音を鳴らす。
// 無い場面では何も鳴らない（コードは呼ぶだけで、どの音かはここで選ぶ）。
struct BattleSounds : HIKARI::Component {
    HIKARI_COMPONENT(BattleSounds, "戦闘の音")
    NOTE("プレイヤーとヒョウタンの動きに合わせて鳴らす効果音です。場面に 1 つ置きます。音が空なら鳴らしません。"
         "音量は設定画面の音量（全体）も効きます。")
    FIELD(HIKARI::Sound, playerDodge, {}, "回避（ローリングを出した時）", HIKARI::Group("プレイヤー"))
    FIELD(float, playerDodgeVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, playerHit, {}, "食らった（のけぞり・吹き飛ばされ）")
    FIELD(float, playerHitVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, playerDrink, {}, "飲む（回復を始めた時）")
    FIELD(float, playerDrinkVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, gourdChargeUp, {}, "溜め（目覚めた砲撃の溜めを始めた時）", HIKARI::Group("ヒョウタン"))
    FIELD(float, gourdChargeUpVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, gourdFire, {}, "撃つ（弾を撃った時）")
    FIELD(float, gourdFireVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, gourdFireIgnite, {}, "火が付く（火を吸って火弾の状態になった時）")
    FIELD(float, gourdFireIgniteVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, gourdFireHit, {}, "火弾が当たる（当たった所で鳴る）")
    FIELD(float, gourdFireHitVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, gourdAbsorb, {}, "吸い取る（斬撃・ナイフを呑み込んだ時）")
    FIELD(float, gourdAbsorbVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, gourdCork, {}, "栓（吸い込みをやめた時）")
    FIELD(float, gourdCorkVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
};

// コードから鳴らす効果音の名前。足す時は BattleSounds に音と大きさの項目を足し、GameSound.cpp の Pick にも足す。
enum class Se {
    PlayerDodge,
    PlayerHit,
    PlayerDrink,
    GourdChargeUp,
    GourdFire,
    GourdFireIgnite,
    GourdFireHit,
    GourdAbsorb,
    GourdCork,
};

namespace GameSound {
// 場面の BattleSounds の音を 2D で鳴らす（無い・空なら何もしない）。
void Play(Se se);
// 場面の BattleSounds の音を position から鳴らす（3D。無い・空なら何もしない）。
void PlayAt(Se se, HIKARI::Vec3 position);
} // namespace GameSound

} // namespace Project_TD2_2
