#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 戦いの効果音。場面に 1 つ置くと、プレイヤー・ヒョウタン・ボスのコードが GameSound::Play で、この音を鳴らす。
// 無い場面では何も鳴らない（コードは呼ぶだけで、どの音かはここで選ぶ）。プレイヤーを止めて流す演出の間
// （FlowCutscene::Playing）は鳴らさない：演出の音は、演出の資産の音のトラックで付ける。
struct BattleSounds : HIKARI::Component {
    HIKARI_COMPONENT(BattleSounds, "戦闘の音")
    NOTE("プレイヤー・ヒョウタン・ボスの動きに合わせて鳴らす効果音です。場面に 1 つ置きます。音が空なら鳴らしません。"
         "音量は設定画面の音量（全体）も効きます。")
    FIELD(HIKARI::Sound, lose, {}, "負け（負けが決まった瞬間。「無惨」の画面）", HIKARI::Group("決着"))
    FIELD(float, loseVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, win, {}, "勝ち（勝ちが決まった瞬間）")
    FIELD(float, winVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, playerDodge, {}, "回避（ローリングを出した時）", HIKARI::Group("プレイヤー"))
    FIELD(float, playerDodgeVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, playerWalk, {}, "足音：歩く（歩いている間、繰り返して流す）")
    FIELD(float, playerWalkVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, playerRun, {}, "足音：走る（走っている間、繰り返して流す。空なら歩くの音）")
    FIELD(float, playerRunVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, playerMinorHit, {}, "軽く食らった（のけぞり。空なら吹き飛ばされの音）")
    FIELD(float, playerMinorHitVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, playerHit, {}, "吹き飛ばされた")
    FIELD(float, playerHitVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, playerDrink, {}, "飲む（回復を始めた時）")
    FIELD(float, playerDrinkVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, playerFall, {}, "倒れる（HP が 0 になった時。負けの音の前）")
    FIELD(float, playerFallVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, gourdChargeUp, {}, "溜め（目覚めた砲撃の溜めを始めた時）", HIKARI::Group("ヒョウタン"))
    FIELD(float, gourdChargeUpVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, gourdDryFire, {}, "空撃ち（煙が足りなくて撃てない時）")
    FIELD(float, gourdDryFireVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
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
    FIELD(HIKARI::Sound, bossSwordSwing, {}, "刀を振る（斬りの振り）", HIKARI::Group("ボス"))
    FIELD(float, bossSwordSwingVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossSlashImpact, {}, "斬りが当たる（プレイヤーに当たった所）")
    FIELD(float, bossSlashImpactVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossSmokeSlash, {}, "煙の斬撃（飛ぶ斬撃を放った時）")
    FIELD(float, bossSmokeSlashVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossSmokeBurst, {}, "煙が爆ぜる（範囲爆発・炎爆）")
    FIELD(float, bossSmokeBurstVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossDash, {}, "踏み込み（突進・間合いを詰める）")
    FIELD(float, bossDashVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossArmorHit, {}, "鎧に当たる（プレイヤーの弾がボスに当たった所）")
    FIELD(float, bossArmorHitVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossMoan, {}, "うめき（弾が当たった時、鎧の音に重ねる）")
    FIELD(float, bossMoanVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(float, bossMoanGapSeconds, 2.5f, "…一度鳴らしたら、次に鳴らすまでの間 (秒。続けて当てても重ねない)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(HIKARI::Sound, bossBombardmentShot, {}, "炎爆：火の玉を空へ放つ")
    FIELD(float, bossBombardmentShotVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossBombardmentImpact, {}, "炎爆：降ってくる小さい火球が着地した所")
    FIELD(float, bossBombardmentImpactVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossFireballLargeFall, {}, "炎爆：空の火の玉そのものが落ち始める")
    FIELD(float, bossFireballLargeFallVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossFireballLargeImpact, {}, "炎爆：火の玉そのものが着弾した所（空なら煙が爆ぜるの音）")
    FIELD(float, bossFireballLargeImpactVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossFireballMediumImpact, {}, "場の火の引爆（回転連撃の後、地面の火が爆ぜた所）")
    FIELD(float, bossFireballMediumImpactVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossMetalImpact, {}, "金属の衝撃（叩きつけ）")
    FIELD(float, bossMetalImpactVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossHeavyBodyfall, {}, "重い着地（飛び上がった後の着地・膝をつく）")
    FIELD(float, bossHeavyBodyfallVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossArmorFall, {}, "鎧が崩れる（倒した時）")
    FIELD(float, bossArmorFallVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossRoar, {}, "咆哮（登場・形態の変わり目）")
    FIELD(float, bossRoarVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossBreathDarkSmoke, {}, "黒煙の吐息（大蛇が黒煙を吐く）", HIKARI::Group("ボス（大蛇）"))
    FIELD(float, bossBreathDarkSmokeVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossElectricCharge, {}, "雷の溜め（雷を落とす前）")
    FIELD(float, bossElectricChargeVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(HIKARI::Sound, bossThunder, {}, "落雷（雷が落ちた所）")
    FIELD(float, bossThunderVolume, 1.0f, "…大きさ", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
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
    BossSwordSwing,
    BossSlashImpact,
    BossSmokeSlash,
    BossSmokeBurst,
    BossDash,
    BossArmorHit,
    BossMetalImpact,
    BossHeavyBodyfall,
    BossArmorFall,
    BossRoar,
    BossBreathDarkSmoke,
    BossElectricCharge,
    BossThunder,
    Lose,
    Win,
    PlayerWalk,
    PlayerRun,
    PlayerMinorHit,
    GourdDryFire,
    PlayerFall,
    BossMoan,
    BossBombardmentShot,
    BossBombardmentImpact,
    BossFireballLargeFall,
    BossFireballLargeImpact,
    BossFireballMediumImpact,
    Count, // 数（音ではない）
};

namespace GameSound {
// 場面の BattleSounds の音を 2D で鳴らす（無い・空なら何もしない）。
void Play(Se se);
// 場面の BattleSounds の音を position から鳴らす（3D。無い・空なら何もしない）。
void PlayAt(Se se, HIKARI::Vec3 position);
// 続けて流す音の枠。1 つの枠では 1 つの音だけが流れる（歩く足音と走る足音は同じ枠で、替わると頭から流し直す）。
enum class Hold { Steps, Count };
// on の間、枠で se を 2D で流し続ける（終わったら頭から流し直す）。off、または音が空なら止める。毎フレーム呼ぶ。
void Keep(Hold hold, Se se, bool on);
} // namespace GameSound

} // namespace Project_TD2_2
