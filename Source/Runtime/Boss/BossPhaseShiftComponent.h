#pragma once

#include <string_view>

#include "HIKARI/Game.h"
#include "BossPhaseShiftSettings.h"

namespace Project_TD2_2 {

// ボスのフェーズの変わり目の演出の部品：ボスと同じ物体に付ける。無ければ演出を切った時と同じ（変わり目は
// Boss.phaseShiftFrames の間、待機のまま）。進めるのは BossSystem（ボスの tick の中）、規則は BossPhaseShiftRules、
// 見た目は BossPhaseShiftVisuals。フェーズ 2 の見た目へ切り替える時（閃光）は、ボスの部品の phaseTwoLookPending に書く
// （体の効果・場の色が読む）。
struct BossPhaseShift : HIKARI::Component {
    HIKARI_COMPONENT(BossPhaseShift, "ボスの変わり目の演出")
    FIELD(bool, shiftEnabled, true, "演出をする（切ると、変わり目は phaseShiftFrames の間、待機のまま）",
          HIKARI::Group("フェーズの変わり目の演出（打ち退け → 太陽を掴む → 燃え上がる → 刀に火 → 一閃）", false))
    NOTE(
        "1 本目の条が空になると、ボスが打ち退けられて座り込み、左手を太陽へ伸ばして掴みます。拳から火が回って胴の煙が"
        "炎に、目が橙赤に、場の色が変わり、立ち上がって刀を拭って火を移し、一閃して待機の構えへ戻ります。動きは骨格の体の"
        "クリップ、カメラと効果の時刻は演出の資産（イベント区間 Shift.<拍>）が受け持ちます。舞台の向きは太陽で決め、"
        "プレイヤーは演出の始めにボスの正面へ置き直します。演出の間、ボスは当たらず、プレイヤーは動けず当たりません。"
        "HP の条は一閃の所から満ちます。")
    FIELD(HIKARI::Sequence, shiftSequence, (HIKARI::Sequence{"f417d9926c1bae81a991107f933b1e26"}),
          "演出の資産（時計・カメラ・イベント区間）")
    FIELD(std::string, shiftClip, "Shift_Fire", "骨格の体に流すクリップ（模型の中の名前）")
    // クリップの長さ (秒。変わり目の長さの上限と、資産に Anim.<クリップ> の段が無い時の流す長さに使う)
    static constexpr float shiftClipSeconds = 18.933f;
    static constexpr float shiftPlaybackRate = 1.0f; // 資産を流す速さ（1 で等速）
    FIELD(std::string, shiftStageSlot, "Stage",
          "カメラが付く舞台の印（資産のバインディングの名前。骨格の体の物体を結ぶ）")
    // 太陽が地平より下（夜）の時は、切ってある時と同じくプレイヤーのいる側を前にする。
    FIELD(bool, shiftFaceSun, true, "舞台の向きを太陽で決める（切るとプレイヤーのいる側を前にする）")
    // 太陽が来る方位（ボスの正面からの度。正は左。演出の資産を作った値と同じに）
    static constexpr float shiftSunStageYawDegrees = 0.0f;
    // 場の縁（Boss.arenaRadius）から寄せるのは、カメラが場の外へ出ないようにするため。
    static constexpr float shiftStageEdgeMargin = 16.0f; // 舞台の真ん中を場の縁からこれだけ内側へ寄せる (m)
    FIELD(bool, shiftPlacePlayer, true, "プレイヤーをボスの正面へ置き直す")
    static constexpr float shiftPlayerDistance = 13.0f;   // …ボスの正面のこの距離 (m)
    static constexpr float shiftPlayerArenaMargin = 3.0f; // …場の縁からの内側の余白 (m)
    // …置く高さ（置く所の地面から足元までの m。ここから落ちて地面に立つ。置く中心の高さは、
    // これにプレイヤーのコライダーの半分の高さを足した所）
    static constexpr float shiftPlayerLift = 0.5f;
    static constexpr float shiftSettleSeconds = 1.4f;        // 渡し：最後のカメラからゲームのカメラへ混ぜる長さ (秒)
    static constexpr float shiftCameraFocusHeight = 3.6f;    // 渡し：ゲームのカメラが見ておく、ボスの足元からの高さ (m)
    static constexpr float shiftClipBlendOutSeconds = 0.35f; // 渡し：クリップから待機の姿へ混ぜる長さ (秒)
    static constexpr int shiftCalmFrames = 45;               // 演出の後、技を選ばない間 (F)
    FIELD(bool, shiftSkippable, true, "飛ばせる")
    FIELD(std::string, shiftSkipAction, "Gameplay.Menu", "飛ばす入力（行動 id）")
    // イベント区間 Shift.Hit：時間を止め、揺らし、胴の煙を弾く。
    FIELD(int, shiftHitStopFrames, 9, "打ち退け：時間を止める長さ (F)", HIKARI::Range(0, 60))
    static constexpr float shiftHitStopScale = 0.05f;  // 打ち退け：止める間の時間の速さ
    static constexpr float shiftHitShake = 0.7f;       // 打ち退け：揺れ（0〜1）
    static constexpr float shiftHitBurst = 3.5f;       // 打ち退け：胴の煙が体から弾け出る速さ (m/秒。0 で出さない)
    static constexpr float shiftHitBurstRadius = 0.9f; // 打ち退け：煙が弾ける半径 (m)
    // イベント区間 Shift.Fall（刀が地面を打つ）。
    static constexpr float shiftFallShake = 0.45f; // 崩れ落ち：揺れ（0〜1）
    static constexpr float shiftFallBurst = 2.0f;  // 崩れ落ち：胴の煙が弾ける速さ (m/秒)
    FIELD(bool, shiftMotionBlur, true, "演出の間、カメラの動きのぼけを強める")
    static constexpr float shiftMotionBlurShutterDegrees = 270.0f; // 動きのぼけ：シャッター角（度。180 が映画の標準）
    static constexpr float shiftMotionBlurMaxPixels = 40.0f;       // 動きのぼけ：長さの上限（1080p の画素）
    // イベント区間 Shift.Leak（胴の煙の域）。
    // 座り込み：継ぎ目から漏れる黒い煙の濃さ（毎秒の密度。0 で出さない）
    static constexpr float shiftLeakDensity = 35.0f;
    static constexpr float shiftLeakRadius = 0.22f; // 座り込み：黒い煙の半径（1 倍の体での m）
    static constexpr float shiftLeakSpeed = 1.2f;   // 座り込み：黒い煙が外へ吹く速さ (m/秒)
    // 薄くするのは、崩れて煙が抜けた姿にして、兜と胴が煙に隠れないようにするため。
    static constexpr float shiftSlumpSmoke = 0.35f; // 座り込み：火が回るまで、胴の煙の量をこの割合まで薄くする（0〜1）
    // イベント区間 Shift.Reach：星の明るさは終わりにここまで強まる。
    static constexpr float shiftReachStar = 0.9f; // 太陽へ伸ばす：太陽の所の画面の星の明るさ
    // イベント区間 Shift.Grab の終わり。
    static constexpr float shiftGrabShake = 0.3f;         // 掴む：揺れ（0〜1。小さく）
    static constexpr float shiftGrabShock = 1.0f;         // 掴む：光を拳へ吸い込む輪の強さ
    static constexpr float shiftGrabShockRadius = 0.9f;   // 掴む：吸い込む輪の出始めの大きさ（画面の高さを 1）
    static constexpr float shiftGrabShockSeconds = 0.32f; // 掴む：吸い込む長さ (秒)
    static constexpr float shiftGrabDim = 0.55f;          // 掴む：画が暗くなる強さ（0〜1）
    static constexpr float shiftGrabDimSeconds = 0.7f;    // 掴む：暗さが戻る長さ (秒)
    // イベント区間 Shift.Ignite。
    static constexpr float shiftFistFuel = 150.0f;     // 拳の火：燃料の強さ
    static constexpr float shiftFistFuelRadius = 0.3f; // 拳の火：半径（1 倍の体での m）
    static constexpr float shiftFistFuelHeat = 3.0f;   // 拳の火：温度
    // 胴の煙の域（粗い格子）の拳の火は塊になるので、見せ場の拳は、拳に付いて動く細かい格子の域のエフェクトで炎の舌にする。
    FIELD(HIKARI::VfxAsset, shiftFistEffect, (HIKARI::VfxAsset{"edcf8748c7bd8c058b9560adf1af1f9a"}),
          "拳の火：拳に付いて動く細かい炎のエフェクト（掴んだ時から、刀に触れて火を移すまで。空なら出さない）")
    static constexpr float shiftFistAmount = 1.0f; // 拳の火：細かい炎の燃料の量（倍率。0 で出さない）
    // イベント区間 Shift.Spread。
    static constexpr float shiftSpreadFuel = 240.0f; // 火が回る：腕を伝う火の燃料の強さ
    static constexpr float shiftSpreadFire = 0.9f;   // 火が回る：胴の煙の火の強さを、Spread の終わりにここまで（0〜1）
    static constexpr float shiftColumnFuel = 620.0f; // 火が回る：胴の煙の柱を降りていく火の燃料の強さ（0 で出さない）
    static constexpr float shiftColumnFuelRadius = 0.42f; // 火が回る：柱を降りる火の半径（1 倍の体での m）
    // 火が回る：回り切った後も、演出の終わりまで柱を燃やし続ける割合（0 で Spread と一緒に止む）
    static constexpr float shiftColumnSustain = 0.3f;
    // 燃え上がり：火の先が胸に届いた瞬間。
    // 燃え上がり：火が胸に届いた瞬間に、胴へ一気に入れる燃料の強さ（0 で出さない）
    static constexpr float shiftFlareFuel = 650.0f;
    static constexpr float shiftFlareRadius = 0.6f;  // 燃え上がり：燃料を入れる半径（1 倍の体での m）
    static constexpr float shiftFlareSeconds = 0.5f; // 燃え上がり：燃料を入れ続ける長さ (秒)
    FIELD(float, shiftFlarePush, 2.0f, "燃え上がり：炎を外へ膨らませる速さ (m/秒。0 で押さない)",
          HIKARI::Range(0.0f, 10.0f))
    static constexpr float shiftFlareShake = 0.5f;         // 燃え上がり：揺れの強さ
    static constexpr float shiftFlareEmbers = 3.0f;        // 燃え上がり：火の粉を何倍にするか
    static constexpr float shiftFlareEmbersSeconds = 1.4f; // 燃え上がり：火の粉が元の量へ戻るまでの秒
    FIELD(HIKARI::VfxAsset, shiftFlareEffect, (HIKARI::VfxAsset{"c88f4265bf5a6c1b1584559dd06e9dad"}),
          "燃え上がり：胸に出すエフェクト（閃き・火花と、演出の終わりまで続く燃えている体の灯。空なら出さない）")
    // 燃え上がり：燃えている体の灯の明るさ（倍率。カメラを渡す間に消える）
    static constexpr float shiftBurnLight = 1.0f;
    // イベント区間 Shift.Field。
    // 場の色：Field の終わりにフェーズ 2 の色のこの割合まで（残りは一閃で）
    static constexpr float shiftFieldWarm = 0.85f;
    // イベント区間 Shift.Fuse：左手が刃に触れた所から、刀身の流体の炎（BossBody の bodyBladeFireEffect）が剣先へ進む。
    // 刀に火を移す：手が触れる所（刃の根元から剣先への割合。触れた時に、ここまで一度に灯る）
    static constexpr float shiftFuseTouchShare = 0.19f;
    // 刀に火を移す：火の先の進み方（1 で一定の速さ。大きいほど出だしが遅く、剣先へ向けて速まる）
    static constexpr float shiftFusePower = 1.5f;
    static constexpr float shiftFuseShake = 0.35f; // 刀に火を移す：触れた瞬間の揺れ（0〜1）
    static constexpr float shiftFuseEdge = 2.2f; // 刀に火を移す：触れた瞬間の刃口の光の強さ（火が剣先へ届くまでに引く）
    FIELD(HIKARI::VfxAsset, shiftIgniteEffect, (HIKARI::VfxAsset{"d0db77d9624c63e2b6a64a65739ecf5d"}),
          "刀に火を移す：火の先に付いて動くエフェクト（火花と光。空なら出さない）")
    // イベント区間 Shift.Wall：ボスの正面に立ち上がる炎の壁（場の火の域）。一閃で壁が爆ぜる。
    static constexpr float shiftWallDistance = 6.2f;    // 火の壁：舞台の足元から正面へこの距離 (m)
    static constexpr float shiftWallHalfWidth = 7.5f;   // 火の壁：半分の幅 (m)
    static constexpr float shiftWallPaintWidth = 1.6f;  // 火の壁：燃える地面として塗る幅 (m。0 で塗らない)
    static constexpr float shiftWallRiseSeconds = 0.4f; // 火の壁：真ん中から端へ広がる長さ (秒)
    static constexpr int shiftWallPoints = 16;          // 火の壁：炎を持ち上げる燃料の点の数（0 で出さない）
    static constexpr float shiftWallFuel = 120.0f;      // 火の壁：燃料の強さ
    static constexpr float shiftWallFuelRadius = 0.55f; // 火の壁：燃料の半径 (m)
    static constexpr float shiftWallFuelHeat = 8.0f;    // 火の壁：燃料の温度
    static constexpr float shiftWallFuelRise = 9.0f;    // 火の壁：上へ吹く速さ (m/秒)
    static constexpr float shiftWallBurstRadius = 2.0f; // 一閃：火の壁に沿って走る炎の塊の半径 (m。0 で出さない)
    static constexpr float shiftWallBurstSpeed = 45.0f; // 一閃：炎の塊が壁に沿って走る速さ (m/秒)
    // 火の壁：立ち上がる時に、真ん中から左右へ走らせる炎の塊の半径 (m。0 で走らせない)
    static constexpr float shiftWallRiseRadius = 1.8f;
    static constexpr float shiftWallRiseSpeed = 32.0f; // 火の壁：立ち上がりの炎の塊が壁に沿って走る速さ (m/秒)
    // イベント区間 Shift.Charge。
    static constexpr float shiftChargeEdge = 2.4f;     // 振りかぶり：刃口の光の強さ
    static constexpr float shiftChargeAura = 1.6f;     // 振りかぶり：体を包む気配（ゆがみ）の強さ
    static constexpr float shiftChargeTension = 0.55f; // 振りかぶり：画の張りつめ（0〜1）
    // イベント区間 Shift.Slash の始め。
    FIELD(bool, shiftSlashMono, true, "一閃：白黒の閃き")
    static constexpr float shiftSlashShock = 1.3f;       // 一閃：衝撃の輪の強さ（1 つ目。0 で出さない）
    static constexpr float shiftSlashShockSecond = 0.8f; // 一閃：遅れて出る衝撃の輪の強さ
    static constexpr float shiftSlashGlint = 2.6f;       // 一閃：刀身を走る光の明るさ
    FIELD(int, shiftSlashHitStopFrames, 7, "一閃：時間を止める長さ (F)", HIKARI::Range(0, 60))
    static constexpr float shiftSlashHitStopScale = 0.04f; // 一閃：止める間の時間の速さ
    static constexpr float shiftSlashShake = 1.0f;         // 一閃：揺れ（0〜1）
    // 一閃の炎の塊（場の火の域。見た目だけ）。
    static constexpr float shiftSlashBlastRadius = 2.4f;    // 一閃：剣先の落ちた所の炎の塊の半径 (m。0 で出さない)
    static constexpr int shiftSlashBlastAlong = 2;          // 一閃：刀身に沿って地面に並べる炎の塊の数
    static constexpr int shiftSlashBlastAhead = 3;          // 一閃：剣先の先へ続ける炎の塊の数
    static constexpr int shiftSlashBlastWaves = 3;          // 一閃：炎の塊を続けて出す回数
    static constexpr float shiftSlashBlastInterval = 0.06f; // 一閃：続けて出す間 (秒)
    static constexpr float shiftRingRadius = 13.0f;         // 一閃：火の輪が広がり切る半径 (m。0 で出さない)
    static constexpr float shiftRingSeconds = 0.26f;        // 一閃：火の輪が広がる長さ (秒)
    static constexpr float shiftRingFadeSeconds = 0.18f;    // 一閃：火の輪の光を下げて消す長さ (秒)
    // 一閃：資産の細い輪の明るさ（0 で出さない。細い輪は地面の予告に見える）
    static constexpr float shiftRingThinGlow = 0.0f;
    static constexpr float shiftFogPush = 9.0f;        // 一閃：地面の霧を外へ押す強さ (m/秒)
    static constexpr float shiftFogPushRadius = 12.0f; // 一閃：霧を押す半径 (m)
    // 飛ばした時は、演出で入れた火を吸い消す。
    static constexpr float shiftSkipQuenchSeconds = 0.3f; // 飛ばした時：演出で入れた火を吸い消す長さ (秒。0 で消さない)
    static constexpr float shiftSkipQuenchRadius = 0.5f;  // 飛ばした時：吸い消す球の半径（1 倍の体での m）
    static constexpr float shiftSkipQuenchRate = 40.0f;   // 飛ばした時：消す速さ (1/秒)

    BossPhaseShiftState state;
};

} // namespace Project_TD2_2
