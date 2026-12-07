#pragma once

#include <string>

#include "HIKARI/Game.h"
#include "HIKARI/Project/VfxTypes.h"
#include "BossRuntime.h"

namespace Project_TD2_2 {

// ボス「霞武士」の本体。HP は同じ物体の Damageable が持ち、ここは技の実行・気絶・浮遊・斬撃を持つ。
// 技の表は Data/ の CSV。どの技を出すかは、同じ物体の行動ツリー（Behavior Tree、Update＝GameCode）が
// BossRules::RequestMove で頼む。
struct Boss : BossRuntime {
    // 編集中も動かす：演出ワークスペースがボスの登場・変わり目の資産を流している間、役者・骨格の体をその時刻の姿にする
    // （GameLoop.cpp の EditorSupport が、編集中のボスを回って見せる。Update は Play の間だけ値を出す）。
    HIKARI_COMPONENT_EDITOR(Boss, "ボス 霞武士")
    FIELD(std::string, movesPath, "Boss/kasumi_bushi_moves_kujata.csv", "技の表（Data/ からの場所）",
          HIKARI::Group("技の表"))
    // モーションの技の区切り：クリップの長さの表（Tools/BossAnim/export_clip_lengths.ps1 が書き出す）と、
    // 区間の表（技ごとの当たりの窓。クリップの何 F 目か）。空・無い時は、アニメーションの列があっても表の長さのまま。
    FIELD(std::string, clipsPath, "Boss/boss_anim_clips.csv",
          "クリップの長さの表（Data/ からの場所。Tools/BossAnim/export_clip_lengths.ps1 が書き出す）")
    FIELD(std::string, segmentsPath, {}, "区間の表（Data/ からの場所。モーションの技の当たりの窓。空なら使わない）")
    FIELD(std::string, aimOffsetsPath, "Boss/boss_aim_offsets.csv",
          "狙いのずれの表（Data/ からの場所。Tools/Verify/verify.py aim が書き出す。空なら体をねじらない）")
    FIELD(std::string, typesPath, "Boss/kasumi_bushi_move_types.csv", "動きの型の既定値の表（Data/ からの場所）")
    FIELD(std::string, rootMotionPath, "Boss/boss_clip_root_motion.csv",
          "クリップの水平の動きの表（Data/ からの場所。貫通の型が駆ける速さと向きに使う。空なら一定の速さ）")
    NOTE("次の技を選ぶ前に CSV の更新を読むため、Play 中の編集は次の技から反映します。")
    FIELD(float, range, 26.0f, "斬撃の飛距離 (m)", HIKARI::Range(1.0f, 200.0f), HIKARI::Group("斬撃の共通の値"))
    FIELD(bool, wavePassThrough, true,
          "飛ぶ斬撃がプレイヤーに当たっても消えず、そのまま飛距離まで飛ぶ（当たるのは 1 回。切ると、当たった所で砕けて"
          "消える。ナイフは当たると消える）")
    FIELD(int, swingFrames, 10, "剣を振り抜く長さ (F)", HIKARI::Range(1, 120))
    FIELD(int, gapSmallFrames, 10, "連撃の構え 小 (F)", HIKARI::Range(0, 300))
    FIELD(int, gapMediumFrames, 20, "連撃の構え 中 (F)", HIKARI::Range(0, 300))
    FIELD(int, gapLargeFrames, 44, "連撃の構え 大 (F)", HIKARI::Range(0, 300))
    FIELD(int, followFrames, 6, "連撃の振り抜き後 (F)", HIKARI::Range(0, 120))
    FIELD(int, feintFrames, 24, "フェイント（遅）の溜め (F)", HIKARI::Range(0, 300))
    FIELD(int, kamaeFrames, 16, "振る前の構え（剣を止めて溜める）(F)", HIKARI::Range(1, 300))
    FIELD(int, raiseFrames, 16, "振り上げ（構えの前に剣を引く）(F)", HIKARI::Range(0, 300))
    FIELD(int, swingInFrames, 6, "振り出し（ゆっくり動き始める）(F)", HIKARI::Range(0, 60))
    FIELD(float, swingPeakShare, 0.66f,
          "振りの速さがいちばん速くなる所（窓の進み 0〜1。そこから振り終わりへ減速して止まる）",
          HIKARI::Range(0.5f, 0.9f))
    // 連段の途中で動きを途切れさせないため、気絶値による体勢崩しは連段の終わりに判定する。
    FIELD(float, poiseFlinchShare, 0.5f, "体勢：連段の後に怯んで跳ぶ気絶値の割合 (0〜1。満ちたらひざまずく)",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, poiseFlinchCooldownSeconds, 8.0f, "体勢：怯みの後、次の怯みを出さない秒数", HIKARI::Range(0.0f, 60.0f))
    FIELD(std::string, poiseFlinchMove, "怯み跳び", "体勢：怯んで跳ぶ技（技の表の名前）")
    // 待機の怯み：技を出していない間（歩き・構え）に続けて当てられると、短くのけぞって動けなくなる。技の途中は
    // 出さない（技は打ち切らない）。体の受けの動き（BossBody の animHitClip）がこれに合わせて流れる。
    FIELD(float, idleStaggerHits, 3.0f, "待機の怯み：続けて何発ぶん当てると怯むか (0 で出さない)",
          HIKARI::Range(0.0f, 100.0f),
          HIKARI::Tip(
              "技を出していない間だけ怯みます（技の途中は当てられても止まりません。その間に当てた分は数えません）。"
              "威力 idleStaggerDamage の弾を 1 発と数え、弱まった弾は少なく、火弾は多く数えます。"))
    FIELD(float, idleStaggerDamage, 120.0f, "…この威力の命中を 1 発とみなす", HIKARI::Range(0.01f, 100000.0f))
    FIELD(float, idleStaggerForgetSeconds, 3.5f, "…これだけ当てないと、数えた分を忘れる (秒)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(int, idleStaggerFrames, 48, "…怯んで動けない長さ (F)", HIKARI::Range(1, 600))
    FIELD(float, idleStaggerCooldownSeconds, 7.0f, "…怯んだ後、次に怯まない秒数", HIKARI::Range(0.0f, 120.0f))
    FIELD(float, idleStaggerPushScale, 1.6f, "…怯ませた当たりの押しの倍率", HIKARI::Range(0.0f, 5.0f))
    FIELD(int, idleStaggerStopFrames, 6, "…怯ませた当たりの止め (F)", HIKARI::Range(0, 30))
    FIELD(bool, breakDuringWindup, false, "技の打ち切り：前隙に「崩せる被弾数」を当てると打ち切る")
    FIELD(bool, stunInterruptsMove, false, "気絶値が技の途中で満ちたら、連段の終わりを待たずにすぐ気絶させる")
    FIELD(float, recoveryDamageScale, 1.3f, "戻り（後隙）に当てた弾の威力の倍率", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, recoveryStunScale, 1.5f, "戻りに当てた弾の気絶値の倍率", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, recoveryHitPushScale, 1.6f, "戻りに当てた時の、当たりの押しの倍率", HIKARI::Range(0.0f, 5.0f))
    FIELD(int, recoveryHitStopFrames, 4, "戻りに当てた時の、当たりの止め (F)", HIKARI::Range(0, 30))
    FIELD(float, damageBase, 6.0f, "威力（空欄時）＝基本", HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, damagePerFrame, 0.15f, "…＋隙 F × この係数", HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.01f))
    FIELD(float, thickness, 0.5f, "斬撃の厚み (m)", HIKARI::Range(0.01f, 5.0f), HIKARI::Step(0.01f))
    FIELD(float, phaseOneHealth, 0.0f, "HP の条 1 本目（フェーズ 1。0 で、Damageable の最大 HP を下の割合で分ける）",
          HIKARI::Range(0.0f, 100000.0f), HIKARI::Group("フェーズと気絶"))
    FIELD(float, phaseTwoHealth, 0.0f,
          "HP の条 2 本目（フェーズ 2。1 本目が空になると満ちる。0 で、Damageable の最大 HP の残り）",
          HIKARI::Range(0.0f, 100000.0f))
    FIELD(float, phaseOneShare, 0.4f, "条の値が 0 の時、ボス全体の HP のうち 1 本目にする割合",
          HIKARI::Range(0.05f, 0.95f))
    FIELD(int, phaseShiftFrames, 90, "変わり目の長さ (F。演出なしの時。演出ありの時は再生と収めの時間)",
          HIKARI::Range(1, 3600))
    NOTE("HP はフェーズごとの条です。1 本目を空にすると、いまの技を打ち切って変わり目に入り（気絶値は 0 に"
         "戻る）、同じ条が 2 本目として満ちて戻ります（余ったダメージは持ち越さない）。2 本目を空にすると撃破。"
         "同じ物体の「被弾と HP」の最大 HP は、この 2 つの値で上書きします。火を残す技・火を使う技は"
         "フェーズ 2 から（技の表の「残す火」の @フェーズ2 と「発生条件」）。")
    FIELD(float, stunMax, 220.0f, "気絶値（これだけたまると気絶）", HIKARI::Range(1.0f, 100000.0f))
    FIELD(float, stunMaxGrowth, 0.25f, "気絶するたびに気絶値を増やす割合（0.25 で 1 回ごとに +25%、0 で増えない）",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.01f))
    FIELD(int, stunLimit, 0, "気絶する回数の上限（0＝上限なし）", HIKARI::Range(0, 99))
    FIELD(int, stunFrames, 180, "気絶している長さ (F)", HIKARI::Range(1, 3600))
    FIELD(int, breakHitStopFrames, 6, "崩し・気絶の止め (F、0 は無効)", HIKARI::Range(0, 30))
    FIELD(float, breakHitStopScale, 0.05f, "崩し・気絶の止め中の時間倍率", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, breakCameraAmplitude, 0.08f, "崩し・気絶のカメラ揺れ幅 (m、0 は無効)", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, breakCameraFrames, 10, "崩し・気絶のカメラ揺れ時間 (F)", HIKARI::Range(0, 120))
    FIELD(float, breakCameraFrequency, 24.0f, "崩し・気絶のカメラ揺れ周波数 (Hz)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, breakRumbleLow, 0.9f, "崩し・気絶の振動：重いモーター (0〜1)", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, breakRumbleHigh, 0.7f, "崩し・気絶の振動：軽いモーター (0〜1)", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, breakRumbleFrames, 12, "崩し・気絶の振動時間 (F、0 は無効)", HIKARI::Range(0, 120))
    FIELD(float, breakBlurShutter, 280.0f, "崩し・気絶の動きのぼかしの一瞬：シャッター角 (度、0 は無効)",
          HIKARI::Range(0.0f, 360.0f))
    FIELD(float, breakBlurPixels, 32.0f, "…ぼかしの長さの上限 (1080p の画素)", HIKARI::Range(0.0f, 64.0f))
    FIELD(int, breakBlurFrames, 12, "…ぼかしが戻るまで (F)", HIKARI::Range(0, 120))
    FIELD(int, breakFlashFrames, 12, "崩し・気絶の本体の光り (F、0 は無効)", HIKARI::Range(0, 120))
    // フェーズ 1 は霞の塊と青白い光、フェーズ 2 は火球と炎の光。
    FIELD(float, breakBlastScale, 1.8f,
          "崩し・気絶の瞬間に体から弾ける塊の大きさ（当たった所の爆発に対する倍。0 で無効）", HIKARI::Range(0.0f, 6.0f))
    NOTE("本体の発光には Damageable の被弾時と同じ材質が必要です。崩した合図は「体から弾ける塊」でも見せます。")
    FIELD(float, stunDamageScale, 1.5f, "気絶中に受けるダメージ (倍)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, stunDecayDelaySeconds, 4.0f, "気絶値が減り始めるまで (秒)", HIKARI::Range(0.0f, 120.0f))
    FIELD(float, stunDecayPerSecond, 20.0f, "気絶値が 1 秒に減る量", HIKARI::Range(0.0f, 10000.0f))
    FIELD(float, stunPerShot, 44.0f, "気絶値：煙弾 1 発", HIKARI::Range(0.0f, 10000.0f))
    FIELD(float, stunReferenceDamage, 120.0f, "…この威力の命中を 1 発とみなす（砲撃の基礎威力）",
          HIKARI::Range(0.01f, 100000.0f))
    NOTE("気絶値は受けた威力に比例してたまります（遠くで弱まった弾は少なく）。気絶中はたまりません。")
    FIELD(float, selectFarDistance, 20.0f, "距離重み 1.0 になる距離 (m)", HIKARI::Range(0.1f, 200.0f),
          HIKARI::Group("技の選び方（行動ツリーの節が使う値）"))
    FIELD(float, selectMinWeight, 0.05f, "重みの下限（得意な距離から一番遠い技にも残す分）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f))
    FIELD(float, selectPower, 2.0f, "得意な距離へのかたより（重みの指数。大きいほど距離に合う技ばかり出る）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, selectRepeatScale, 0.5f, "直前に始動した技の重み (倍)", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    // 行動ツリーの「選び方」が rotate の節に効く（同じ技を続けない・偏らせない）。
    FIELD(float, rotateBlockSeconds, 8.0f, "偏り防止：直前の技を、始めてからこの秒数は続けて出さない（0 で切）",
          HIKARI::Range(0.0f, 60.0f), HIKARI::Step(0.5f))
    FIELD(float, rotateSkipPercent, 60.0f, "偏り防止：2 つ前・3 つ前の技を見送る確率 (%)", HIKARI::Range(0.0f, 100.0f),
          HIKARI::Step(1.0f))
    FIELD(float, moveHitBoost, 1.0f, "待機・移動中の被弾 1 回ごとの突進系の重み (+倍)", HIKARI::Range(0.0f, 10.0f))
    FIELD(int, moveHitMax, 5, "…数える被弾の上限 (回)", HIKARI::Range(0, 40))
    FIELD(float, interruptPower, 3.0f, "割り込みの技の、得意な距離へのかたより（重みの指数）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(int, comboMaxChain, 3, "コンボの最大連続 (技の数)", HIKARI::Range(1, 10))
    FIELD(int, recoveryGuardFrames, 30, "後隙のうち、割り込み・反応で切り上げない最初の F", HIKARI::Range(0, 600))
    FIELD(float, comboChancePercent, 65.0f, "コンボ確率（表の「コンボ確率%」が空欄のとき）(%)",
          HIKARI::Range(0.0f, 100.0f), HIKARI::Step(1.0f))
    FIELD(float, rollAxisDegrees, 45.0f,
          "ローリングの向き：ボスへ向かう・離れる向きからこの角度以内なら前後、外れたら横 (度)",
          HIKARI::Range(0.0f, 90.0f), HIKARI::Step(1.0f))
    FIELD(int, watchShotChainFrames, 40, "射撃：前の弾からこの F 以内に撃てば「続けて撃った」と数える",
          HIKARI::Range(1, 600))
    FIELD(float, watchShotAimMargin, 0.5f, "射撃：狙いの線が体の半径＋この距離以内を通ればボスへ向いている (m)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))
    FIELD(int, watchLogFrames, 30, "立ち位置のログ（SeeStance）の間隔 (F。0 で出さない)", HIKARI::Range(0, 600))
    // 咎められた技の変化：入なら、技の表の「変化確率%」を、その技の後隙に当てられた回数（punishSwitchMaxHits
    // 回まで）× punishSwitchPerHit 倍だけ増やす（例：0.5 で 2 回当てられると 2 倍）。既定は切（表のまま）。
    FIELD(bool, punishSwitchEnabled, false, "咎められた技ほど変化しやすくする（技の表の「変化確率%」を増やす）")
    FIELD(float, punishSwitchPerHit, 0.5f, "…後隙に当てられた 1 回ごとに変化確率を何倍増やすか (+倍)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))
    FIELD(int, punishSwitchMaxHits, 4, "…数える回数の上限 (回)", HIKARI::Range(0, 100))
    NOTE("どの技を出すかは、同じ物体の Behavior Tree（木は KasumiBushi_Kujata、Update は GameCode）が決めます。"
         "技の間の待ち・連続攻撃とみなす命中数と時間は、木の節（待ち／連続攻撃された）で調整します。"
         "プレイヤーへの反応（回復・吸い込み・ローリング・密着を咎める）は、木の枝「プレイヤーへの反応」の"
         "節（条件と反応の間隔）で調整します。"
         "距離重み・発生条件・コンボ先・コンボ確率は技の表の列です。")
    // 体の大きさに合わせ、体を基準にした近づく距離や止まる距離も同じ比率で調整する。
    FIELD(float, bodyHalfHeight, 3.375f, "体の高さの半分 (m)", HIKARI::Range(0.1f, 20.0f),
          HIKARI::Group("体と浮遊", false))
    FIELD(float, bodyRadius, 1.35f, "体の半径 (m)", HIKARI::Range(0.05f, 10.0f))
    FIELD(HIKARI::Vec3, arenaCenter, (HIKARI::Vec3{0.0f, 3400.0f, 0.0f}), "戦場の中心（地面）")
    FIELD(float, arenaRadius, 40.0f, "動ける半径 (m)", HIKARI::Range(1.0f, 500.0f))
    FIELD(float, walkSpeed, 2.2f, "移動の速さ (m/秒)", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, floatMin, 0.2f, "浮く高さ 最低 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, floatMax, 1.4f, "浮く高さ 最高 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, floatBob, 0.12f, "上下にゆれる幅 (m)", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, idleTurnRate, 240.0f, "待機中に振り向く速さ (度/秒)", HIKARI::Range(0.0f, 3600.0f))
    FIELD(float, preTurnRate, 360.0f, "前隙に振り向く速さ (度/秒)", HIKARI::Range(0.0f, 3600.0f))
    FIELD(float, overheadTurnRate, 220.0f, "上段の前隙に振り向く速さ (度/秒)", HIKARI::Range(0.0f, 3600.0f))
    FIELD(float, stringGapTurnRate, 200.0f, "連撃の構えの間に振り向く速さ (度/秒)", HIKARI::Range(0.0f, 3600.0f))
    // 溜め：攻撃中の、当たりの無い区間が chargeMinFrames F 以上続く所（溜め横の、軽い一刀と重い一刀の間など）。溜めの間は
    // プレイヤーの方へ向き続け、溜めの後の一刀は大きい剣気を放つ。連撃の型の構えは、上の項目のまま。
    FIELD(int, chargeMinFrames, 120, "溜めとみなす長さ：攻撃中に当たりの無い区間がこの F 以上続くと溜め",
          HIKARI::Range(1, 3600))
    FIELD(float, chargeTurnRate, 160.0f, "溜めの間に振り向く速さ (度/秒。0 で向き直らない)",
          HIKARI::Range(0.0f, 3600.0f))
    FIELD(float, chargeWaveScale, 1.6f,
          "溜めの後の一刀が放つ剣気の大きさの倍率（判定サイズに掛ける。エフェクトと吸える範囲も同じ倍率）",
          HIKARI::Range(0.1f, 5.0f))
    // 狙いのずれ：剣の技の当たりの区間が始まる aimTwistLeadFrames F 前から、表の角度へ体を
    // aimTwistTurnRate 度/秒でねじる。
    // 角度が aimTwistMax 度を超える斬りはねじらない（横や背中を向いて振ることになるので）。
    // 80 度は、避けながらの攻撃2（刀がボスの左 72〜77 度に落ちる）を回せる値。
    FIELD(float, aimTwistTurnRate, 360.0f, "狙いのずれ：剣の技の前に体をねじる速さ (度/秒)",
          HIKARI::Range(0.0f, 3600.0f))
    FIELD(float, aimTwistMax, 80.0f, "狙いのずれ：これより大きくねじる斬りはねじらない (度)",
          HIKARI::Range(0.0f, 180.0f))
    FIELD(int, aimTwistLeadFrames, 20, "狙いのずれ：当たりの区間の何 F 前からねじり始めるか (F)", HIKARI::Range(0, 240))
    FIELD(int, deadVanishDelayFrames, 60, "撃破されてから体が縮み始めるまで (F)", HIKARI::Range(0, 3600),
          HIKARI::Group("撃破の後", false))
    FIELD(int, deadVanishFrames, 30, "体が縮んで消えるまでの長さ (F。0 で待ちの後すぐ消える)", HIKARI::Range(0, 3600))
    NOTE("体の姿勢（傾き・屈み）は骨格の体の動画が見せます。地面や画面に予告は出しません（ソウルライク）。")
    // 中心どうしの距離は、体の倍率をそのまま掛ける。振りの型の握りも同じ倍率で前へ出るので、半径の差を足すだけだと、
    // プレイヤーが刀の根元に入り、横なぎの刀が頭上を通って当たらない（握りからプレイヤーまでの間を保つ）。
    FIELD(float, dashStopDistance, 4.266f, "瞬間突進：プレイヤーの手前で止まる距離 (m)", HIKARI::Range(0.0f, 30.0f),
          HIKARI::Group("動きの型ごとの体の動き", false))
    FIELD(int, overheadLeapFrames, 18, "上段溜め：前隙の終わりに前へ跳び込む長さ (F。0 で跳ばない)",
          HIKARI::Range(0, 120))
    FIELD(float, overheadLeapHeight, 1.2f, "上段溜め：跳び込みの弧の高さ (m)", HIKARI::Range(0.0f, 10.0f))
    // 空中で終わった技（跳躍）から続いた斬りの技は、前隙の始めの comboLandFrames F で落ちて着地する。
    FIELD(int, comboLandFrames, 6, "空中で終わった技から続いた斬りの技が、前隙の始めに着地するまで (F)",
          HIKARI::Range(1, 60))
    FIELD(float, overheadLeapStop, 4.8f, "上段溜め：跳び込んで着地する、プレイヤーからの距離 (m)",
          HIKARI::Range(0.0f, 30.0f))
    FIELD(float, overheadLeapMax, 6.0f, "上段溜め：跳び込みの最長 (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, overheadLeapBack, 2.0f, "上段溜め：近すぎる時に後ろへ跳び退く最長 (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(int, dashSlideFrames, 20, "突進横なぎ：前隙の終わりに、低く滑って詰める長さ (F。短いほど速い)",
          HIKARI::Range(1, 120))
    FIELD(float, slashApproachSpeed, 1.2f, "横斬り・縦斬り：前隙に歩く速さ (m/秒)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, stringApproachSpeed, 1.6f, "連撃：前隙に近づく速さ (m/秒)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, stringApproachStop, 3.942f, "連撃：これより近いと近づかない (m)", HIKARI::Range(0.0f, 30.0f))
    // 滑って入る：表の「滑って入る m」がある斬りの技は、前隙の終わりのこの F で、プレイヤーからこの距離 (m)
    // の所へ低く滑って詰める（突進と同じ滑らかな速さ。もう近ければ動かない）。
    FIELD(int, slideInFrames, 16, "滑って入る：前隙の終わりに滑る長さ (F。表の「滑って入る m」がある斬りの技)",
          HIKARI::Range(1, 120))
    FIELD(float, slideInStopDistance, 4.0f, "滑って入る：プレイヤーの手前で止まる距離 (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, overheadLungeDistance, 2.43f, "上段：前隙の終わりの踏み込み (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, stepInClearance, 1.62f, "踏み込み：プレイヤーとの間に残す距離 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, walkInStopDistance, 6.507f, "間合いを詰める：横歩きに切り替える距離 (m)", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, walkInSpeedScale, 1.25f, "間合いを詰める：歩く速さの倍率", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, backstepDistance, 4.725f, "後ろへ下がる：距離 (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, backstepHeight, 0.84375f, "後ろへ下がる：跳ねる高さ (m)", HIKARI::Range(0.0f, 10.0f))
    // 後ろ跳びの重さ（後ろへ下がる技の跳び）：跳ぶ長さの始めの backstepTakeoffShare は動かずに蹴り、
    // 終わりの backstepLandShare は着地して止まる。間の空中は、速さが始めと終わりで 0 の曲線で、backstepPeakShare
    // （空中の長さに対する割合）で最も速い。
    FIELD(float, backstepTakeoffShare, 0.17f, "後ろ跳び：始めに動かずに沈んで蹴る割合（跳ぶ長さに対して）",
          HIKARI::Range(0.0f, 0.5f))
    FIELD(float, backstepLandShare, 0.2f, "後ろ跳び：終わりに着地して沈んで戻る割合（跳ぶ長さに対して）",
          HIKARI::Range(0.0f, 0.5f))
    FIELD(float, backstepPeakShare, 0.35f, "後ろ跳び：空中で最も速い所（空中の長さに対する割合）",
          HIKARI::Range(0.1f, 0.9f))
    FIELD(float, jumpHeight, 3.6f, "跳躍：跳ぶ高さ (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, jumpCrouchShare, 0.28f, "跳躍：前隙のうち跳ぶ前の割合（残りで跳ぶ）", HIKARI::Range(0.0f, 0.95f),
          HIKARI::Step(0.01f))
    FIELD(int, spinCoilFrames, 14, "回転斬り：体を逆へ捻り込む長さ (F)", HIKARI::Range(1, 60))
    FIELD(float, spinCoilDegrees, 120.0f, "回転斬り：逆へ捻り込む角度 (度)", HIKARI::Range(0.0f, 270.0f))
    FIELD(float, spinTurns, 1.0f, "回転斬り：攻撃中に回る回数（捻りを戻した後。1 で 1 回転）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, spinRingShare, 0.45f, "回転斬り：霞の輪を出す、回りの進み (0〜1)", HIKARI::Range(0.0f, 1.0f))
    // 回転→霞の輪：始まりの半径から判定サイズまで、斬撃速度で広がる。消えた所に残り煙を 6 か所置く。
    FIELD(float, kickRingStartRadius, 1.512f, "回し蹴り：霞の輪の始まりの半径 (m。最大は表の判定サイズ)",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, kickResidueScale, 0.6f, "回し蹴り：輪が消えた所の残り煙（斬撃の 2 m ぶんの何倍、6 か所）",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, kickResidueRadiusShare, 0.7f, "回し蹴り：残り煙を置く円（最大半径の何倍）", HIKARI::Range(0.0f, 2.0f))
    // 範囲爆発の跳び込み（クリップの範囲爆発だけ）：霞の輪を放つ（叩きつける）burstLeapFrames F 前（2 回目からは
    // burstLeapFramesLater F 前。モーションの 2 回目は溜めて伸び上がるのが早い）に飛び上がる。初めの
    // burstLeapRiseShare の間（溜め）はその場で真上へ上がり、残りの間に、降り始めた時のプレイヤーの所（burstLeapStop m
    // 手前。burstLeapMax m まで）へ加速しながら降りて、輪を放つ tick に着地する。叩きつけごと（二連撃なら 2 回）に跳ぶ。
    // 着地点は降り始めに決めるので、降り始めたのを見て引けば外せる。
    // 着地の瞬間に、半径＝表の判定サイズの円の中へ 1 回だけ当て、広がる霞の輪は見た目だけにする。
    FIELD(bool, burstLeap, true,
          "範囲爆発：叩きつけのたびに飛び上がり、プレイヤーの所へ着地して、着地の瞬間に円の中へ当てる（切ると、その場で"
          "回り、広がる輪の縁で当てる）")
    FIELD(int, burstLeapFrames, 60, "…飛び上がってから着地するまで：1 回目 (F)", HIKARI::Range(1, 240))
    FIELD(int, burstLeapFramesLater, 90, "…飛び上がってから着地するまで：2 回目から (F)", HIKARI::Range(1, 240),
          HIKARI::Tip("着地は輪を放つ tick のまま、飛び上がるのを早める。範囲爆発二連撃のモーションは、2 回目の溜めで"
                      "伸び上がるのが叩きつけの約 90F 前（クリップの 146F 目ごろ）。"))
    FIELD(float, burstLeapRiseShare, 0.6f,
          "…そのうち、その場で真上へ上がる割合（残りでプレイヤーの所へ降りる。着地点は降り始めに決める）",
          HIKARI::Range(0.0f, 0.95f), HIKARI::Step(0.05f))
    FIELD(float, burstLeapHeight, 6.0f, "…跳ぶ高さ (m)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, burstLeapStop, 0.0f, "…着地する所：プレイヤーの何 m 手前か (m。0 で真上から)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, burstLeapMax, 18.0f, "…跳ぶ距離の最長 (m)", HIKARI::Range(0.0f, 60.0f))
    // 地面に残す火の形（形そのものは技の表の「残す火」。交差の線の長さと、上段溜めの池を置く前の距離）
    FIELD(float, burnCrossLength, 7.0f, "残す火「交差」：X の 1 本の長さ (m。狙った所で 2 本が交わる)",
          HIKARI::Range(0.1f, 40.0f))
    FIELD(float, burnLineLag, 1.2f, "残す火「線」：火が飛ぶ刃の後ろへ遅れる距離 (m。0 だと刃の真下から燃える)",
          HIKARI::Range(0.0f, 10.0f))
    // 線は、斬撃の進む向きに直交する短い横線を、進みに合わせて詰めて重ねる（端がぎざぎざの帯。縦の帯を並べた時の
    // 隙間を出さない）。横線ごとに長さと左右のずれをばらつかせる。
    FIELD(float, burnLineStep, 1.0f, "…横線を重ねる間隔（斬撃が進む m ごとに 1 本）", HIKARI::Range(0.2f, 10.0f))
    FIELD(float, burnLineLengthMin, 1.7f, "…横線の長さ：表の「火の幅」のこの倍から", HIKARI::Range(0.1f, 10.0f))
    FIELD(float, burnLineLengthMax, 2.2f, "…この倍まで（横線ごとにばらつく）", HIKARI::Range(0.1f, 10.0f))
    FIELD(float, burnLineShift, 0.5f, "…横線の中心を左右へずらす幅 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, burnLineThickness, 1.2f, "…横線の太さ (m。間隔より太くすると、横線どうしがつながる)",
          HIKARI::Range(0.1f, 10.0f))
    FIELD(float, burnPoolForward, 2.5f, "残す火「池」：上段溜めの池を置く所（ボスの前 m。振り下ろした所）",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, absorbCatchRange, 5.0f, "吸い込み：斬撃・ナイフを吸える距離 (m)", HIKARI::Range(0.0f, 50.0f),
          HIKARI::Group("吸い込み", false))
    FIELD(float, absorbCatchAngle, 60.0f, "吸い込み：吸える角度（片側、度）", HIKARI::Range(0.0f, 180.0f))
    FIELD(float, absorbCatchNear, 1.5f, "吸い込み：向きを問わず吸える近さ (m)", HIKARI::Range(0.0f, 10.0f))
    // 捕まえた斬撃・ナイフを、ヒョウタンの口へ引き込む。入りきるまでの tick、初めゆっくり・終わり速くの強さ、
    // 巻き込む弧（出だしの向きを口への線から横へ振る角度）、入りきる時の大きさ、同時に捕まえた分を順に入れる間隔。
    FIELD(int, absorbPullFrames, 18, "引き込み：捕まえた斬撃が口へ入りきるまで (F)", HIKARI::Range(1, 240))
    FIELD(int, knifePullFrames, 10, "引き込み：捕まえたナイフが口へ入りきるまで (F)", HIKARI::Range(1, 240))
    FIELD(float, absorbPullEasePower, 2.0f, "引き込み：初めゆっくり・終わり速くの強さ（1 は一定の速さ）",
          HIKARI::Range(0.1f, 8.0f))
    FIELD(float, absorbPullSwirlDegrees, 30.0f, "引き込み：巻き込む弧（出だしを口への線から横へ振る角度、度）",
          HIKARI::Range(0.0f, 85.0f))
    FIELD(float, absorbPullEndScale, 0.12f, "引き込み：入りきる時の大きさ（元の大きさに対する割合）",
          HIKARI::Range(0.01f, 1.0f))
    FIELD(int, absorbPullStaggerFrames, 3, "引き込み：同時に捕まえた分を、順に入れる間隔 (F)", HIKARI::Range(0, 60))
    FIELD(float, absorbPullTurn, 0.0f, "引き込み：三日月の端を口へ向ける割合（0 は向きを変えない）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, absorbPullFly, 0.6f, "引き込み：刃の霧の量（飛んでいる時を 1 として。0 は霧を出さない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, absorbPullPinch, 0.45f, "引き込み：入りきる時の刃の細さ（厚み・前後の倍率。1 はそのまま）",
          HIKARI::Range(0.05f, 1.0f))
    // 入りきった後、エフェクトを止めるまで。域に残った霧は、斬撃のエフェクトの資産の層が消す：引き込みの間は「Wing Eat
    // Upper・Lower」（捕まっている間だけ働く、吸収だけの箱）が、刃が細るのに合わせて翼を端から消し、入りきった後は
    // 「Swallow Clear」が域の全体を消す。消す速さは層の吸収、翼を消し始める所（刃の端からの余裕）は層の位置で決める。
    FIELD(float, absorbPullFadeSeconds, 0.3f, "引き込み：入りきった後、残った霧と光が消えるまで (秒)",
          HIKARI::Range(0.0f, 2.0f),
          HIKARI::Tip("域に残った霧は、斬撃のエフェクト（BossSlashSmoke・BossSlashWave）の層が消します：引き込みの間は"
                      "「Wing Eat Upper・Lower」が両翼を端から、入りきった後は「Swallow Clear」が全体を消します。消す"
                      "速さは層の吸収、翼を消し始める位置は Wing Eat の層の位置で調整します。この秒は、Swallow Clear が"
                      "消し切るより長くします（短いと、残った霧がエフェクトと一緒に急に消えます）。"))
    // 噛む：吸い込みに捕まった瞬間、刃の光の層を膨らませる量（光の層の大きさに足す）と、引くまで（秒）。
    FIELD(float, absorbBiteGlow, 0.9f, "噛む：捕まった瞬間に、刃の光の層を膨らませる量（0 は膨らませない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, absorbBiteGlowSeconds, 0.14f, "…膨らみが引くまで (秒)", HIKARI::Range(0.01f, 2.0f))
    FIELD(HIKARI::VfxAsset, absorbTrailEffect, (HIKARI::VfxAsset{"957767dbeb0c51292669eeaf55bab604"}),
          "引き込み：刃が通った所に残す光の尾のエフェクト（空なら出さない）")
    FIELD(HIKARI::Vec3, absorbTrailMistColor, (HIKARI::Vec3{1.10f, 1.55f, 2.10f}), "…霞の刃・ナイフの尾の色と明るさ")
    FIELD(HIKARI::Vec3, absorbTrailFireColor, (HIKARI::Vec3{2.40f, 1.05f, 0.30f}), "…火の刃の尾の色と明るさ")
    FIELD(float, introDrawSlowScale, 0.35f, "効果：スローの間の時間の倍率（変わり目の閃光も使う）",
          HIKARI::Range(0.05f, 1.0f),
          HIKARI::Group("演出の効果（登場・フェーズの変わり目の演出が共通で使う閃光・白黒の閃き・揺れ・停止）", false))
    FIELD(float, introEyesFlare, 2.0f, "効果：目の閃きの強さ（0 で出さない）", HIKARI::Range(0.0f, 8.0f))
    FIELD(HIKARI::VfxAsset, introSlashFlashEffect, (HIKARI::VfxAsset{"c7a41d6be2f0483a9d15b0e36f7a2c18"}),
          "効果：刀身の上で弾ける閃光のエフェクト（空なら出さない）")
    FIELD(float, introSlashFlashScale, 2.0f, "効果：閃光の大きさ（0 で出さない）", HIKARI::Range(0.0f, 10.0f))
    // 白黒の閃き（全画面の効果。Assets/Post/BossImpactMono）：白と黒の境・硬さ・明るさは、効果の資産の項目で変える。
    FIELD(HIKARI::PostProfile, introSlashMonoProfile, (HIKARI::PostProfile{"9e45ffde0ff4c6ee90345798c55b262f"}),
          "効果：白黒の閃きの効果のプロファイル（BossImpactMono。空なら出さない）")
    FIELD(float, introSlashMonoInvertSeconds, 0.035f, "白黒の閃き：反転した白黒を出す長さ（実時間の秒）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, introSlashMonoHoldSeconds, 0.05f, "白黒の閃き：反転しない白黒を出す長さ（実時間の秒）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, introSlashMonoFadeSeconds, 0.12f, "白黒の閃き：色へ戻る長さ（実時間の秒）", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, introSlashMonoStrength, 1.0f, "白黒の閃き：強さ（0 で出さない）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, introAccentShake, 0.14f, "手応え：強い拍のカメラの揺れ幅 (m。0 で揺らさない)",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(int, introAccentShakeFrames, 16, "手応え：揺れの長さ (F)", HIKARI::Range(0, 120))
    FIELD(float, introAccentShakeFrequency, 20.0f, "手応え：揺れの速さ", HIKARI::Range(1.0f, 60.0f))
    FIELD(float, introAccentFovDegrees, 2.5f, "手応え：強い拍で画角を一瞬広げる量（度。0 で動かさない）",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, introHitStopScale, 0.1f, "手応え：時間を止めている間の時間の速さ", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, introAccentRumble, 0.6f, "手応え：振動の強さ（0 で出さない）", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, introAccentRumbleFrames, 12, "手応え：振動の長さ (F)", HIKARI::Range(0, 120))
    FIELD(float, introRumbleFrequency, 6.0f, "続けて出す画面の揺れ（前触れ・刀を握る間）の速さ（1 秒の回数）",
          HIKARI::Range(0.5f, 30.0f))
    // 刀身の光（BladeEdge）は登場と変わり目の演出の間だけ。戦いの間の刀の光は BossBlade のまま。
    FIELD(float, introBladeEdgeGlow, 6.0f, "刀身の光：刃口の細い線の明るさ（画面基準。登場・変わり目の演出）",
          HIKARI::Range(0.0f, 64.0f))
    FIELD(HIKARI::Entity, animBodyObject, {}, "骨格の体の物体（模型と動画の部品を持つ。無ければ使わない）",
          HIKARI::Group("骨格の体（技をモーションで見せる体。登場の役者と同じ骨格）", false))
    NOTE(
        "この物体（模型と動画の部品を持つ）をボスの足元と向きに置いて流します。待機のクリップはどの状態でも流し、"
        "技のクリップは技の表の「アニメーション」の列、長さはクリップの長さの表と区間の表で決まります。流せるクリップが"
        "無い間は隠します。「クリップの刀で当てる」を入れると、"
        "刀の当たり・斬撃の面・刀の煙・刀光がクリップの刀の骨に付いて行きます（当たりの窓は区間の表どおり）。")
    FIELD(float, animBodyScale, 1.0f, "骨格の体の大きさの倍率", HIKARI::Range(0.1f, 10.0f))
    FIELD(std::string, animBodyIdleClip, {}, "技を出していない間に繰り返すクリップ（空なら技のクリップの間だけ出す）")
    FIELD(float, animBodyBlendSeconds, 0.15f, "クリップを替える時に混ぜる長さ (秒)", HIKARI::Range(0.0f, 2.0f))
    // 技のクリップの終わりの姿と待機の姿は、腕で 70〜110 度ほど違う。0.15 秒では一気に戻って見えるので、
    // 演出から戻す長さ（0.35 秒）にそろえる。
    FIELD(float, animBodyReturnSeconds, 0.35f,
          "技のクリップから待機の姿へ戻す長さ (秒。収めのクリップが無い技・途中で打ち切られた技。なめらかな曲線)",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(std::string, animBodyRecoverSuffix, "_Rec",
          "収めのクリップの名前の後ろ（技のクリップ名＋これ。模型にあれば、技を流し切った後に流してから待機へ。"
          "空なら使わない）")
    // 収めの終わりの姿と待機の始めの姿は、まだ 20〜40 度ほど違う。0.3 秒で混ぜると剣先が速く動いて残光が明るく出たので、
    // 長めにする。
    FIELD(float, animBodyRecoverIdleSeconds, 0.6f, "収めのクリップの終わりから待機の姿へ混ぜる長さ (秒)",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(bool, animBodyClipSword, true,
          "クリップの刀で当てる（当たり・斬撃・刀の煙・刀光をクリップの刀の骨に合わせる）")
    FIELD(std::string, animBodySwordNode, "Sword", "刀の骨の名前（模型の節点）")
    FIELD(std::string, animBodyLeftHandNode, "LeftHand", "左手の骨の名前（模型の節点。左手の技の弾を出す所）")
    // 左手が柄に近い間は、霧をまとう刀の見た目に合わせて当たりも伸ばす。
    FIELD(float, animBodyTwoHandNear, 0.9f, "両手の霧の刀：左手が柄からこの距離 (m) 以下で両手で握った",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, animBodyTwoHandFar, 1.4f, "…この距離 (m) 以上で片手（間はなめらかに）", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, animBodyTwoHandReach, 2.5f, "…両手で握った刀の当たりを剣先の先へ伸ばす長さ (m)",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, animBodyTwoHandMist, 0.0f, "…刀身に沿って場の霧へ入れる霧（毎秒。剣の煙と同じ単位。0 は出さない）",
          HIKARI::Range(0.0f, 500.0f))
    FIELD(float, animBodyTwoHandMistRadius, 1.2f, "…霧を入れる半径 (m)", HIKARI::Range(0.1f, 10.0f))
    FIELD(float, animBodyLeftHandMist, 0.0f, "左手にまとう霧（毎秒。剣の煙と同じ単位。0 は出さない）",
          HIKARI::Range(0.0f, 500.0f))
    FIELD(float, animBodyLeftHandMistRadius, 0.9f, "…霧を入れる半径 (m)", HIKARI::Range(0.1f, 10.0f))
    FIELD(float, animBodyLeftHandMistSwirl, 3.0f, "…霧が左手の周りを回る速さ (m/秒)", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, kasumiStepDistance, 4.5f, "跳ぶ距離 (m。技の表の「跳ぶ距離 m」が空欄の行)", HIKARI::Range(0.5f, 20.0f),
          HIKARI::Group("霞歩（横っ飛び）とかわし", false))
    FIELD(float, kasumiStepHeight, 0.6f, "跳ぶ弧の高さ (m。表の「跳ぶ高さ m」が空欄の行)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, kasumiStepDiagonalDegrees, 45.0f, "斜め前・斜め後ろの角度（真横から前・後ろへ、度）",
          HIKARI::Range(5.0f, 85.0f))
    FIELD(float, kasumiStepOrbit, 1.0f,
          "真横へ跳ぶ時、プレイヤーを中心に回る向きへ曲げる割合（1 で同じ距離に降りる。0 でまっすぐ横＝遠ざかる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, kasumiStepEasePower, 1.6f, "跳び出しの鋭さ（1 で一定の速さ。大きいほど速く跳び出す）",
          HIKARI::Range(1.0f, 4.0f))
    FIELD(float, kasumiStepTurnRate, 360.0f, "跳ぶ間にプレイヤーへ向き直る速さ (度/秒)", HIKARI::Range(0.0f, 3600.0f))
    FIELD(float, kasumiStepEdgeMargin, 1.0f, "戦場の縁からこれだけ内側に降りる (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, kasumiStepPlayerGap, 3.0f, "プレイヤーの中心からこれより近くへは降りない (m)",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, kasumiStepFireClearance, 1.35f, "行き先のこの半径が燃えていたら跳ばない (m)",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(int, kasumiStepGuardFrames, 0, "弾をかわす霞歩：跳び始めから当たらない (F。0 は体が動いた分だけでよける)",
          HIKARI::Range(0, 30))
    FIELD(int, evadeStepFrames, 30,
          "避けながら斬る技（表の「跳ぶ向き」がある剣の技）：前隙の始めから、横へ滑り終えるまで (F。距離・高さは表)",
          HIKARI::Range(1, 240))
    FIELD(float, kasumiStepLandPush, 0.8f, "着地で足元の霧を押す大きさ（爆発の押しに対する倍。0 で押さない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(int, kasumiStepDodgeMax, 2, "続けてかわせる回数", HIKARI::Range(1, 10))
    FIELD(float, kasumiStepDodgeChainSeconds, 8.0f, "続けたとみなす間 (秒。前のかわしからこれより空けば数え直す)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, kasumiStepDodgeLockSeconds, 5.0f, "使い切った後、かわさない間 (秒)", HIKARI::Range(0.0f, 60.0f))
    FIELD(bool, kasumiStepRestWhileSpent, true, "かわさない間は様子見の霞歩も出さない")
    FIELD(float, kasumiStepSpentSmoke, 0.35f, "かわさない間の胴の煙の量（ふだんに対する倍）", HIKARI::Range(0.0f, 1.0f))
    NOTE("霞歩の向き・跳ぶ F・着地の止まり（後隙）・様子見の後に何をするか（コンボ先と重み）は技の表の行"
         "（型 kasumiStep）。射撃をかわすか（確率・間隔・反応の遅れ）と、かわした後の反撃は行動ツリーの枝"
         "「射撃をかわす」。地面や画面に印は出さず、かわさない間は胴の煙が薄くなるだけです。")
    // 貫通の型：技の表の「追尾を止める F」（技を始めてからの F）で向きと長さを決め、クリップの進みの曲線どおりに駆ける。
    FIELD(float, pierceOvershoot, 6.0f, "駆ける長さ：プレイヤーまでの距離＋この長さ (m。プレイヤーを越えて止まる)",
          HIKARI::Range(0.0f, 20.0f), HIKARI::Group("貫通（プレイヤーを突き抜けて駆ける斬り）", false))
    FIELD(float, pierceMinDistance, 6.0f, "駆ける長さの最短 (m)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, pierceMaxDistance, 20.0f, "駆ける長さの最長 (m。戦場の縁ではさらに縮める)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, pierceDashRate, 1.5f,
          "駆ける速さ：向きを決める F から駆け終える F まで、クリップ（姿・振り）と進みをこの倍で流す（倍。"
          "大きいほど速く駆け抜ける。1 でクリップどおり。同じ長さを短い時間で駆ける）",
          HIKARI::Range(0.5f, 4.0f))
    FIELD(
        bool, pierceAlignTravel, true,
        "クリップの中で駆ける向き（体の正面からずれている）をプレイヤーへ合わせて体を回す（切ると正面を向けて駆ける）")
    FIELD(int, pierceAlignLeadFrames, 30,
          "…向きを決める F の何 F 前から体を回し始めるか (F。0 で決める F に一度に回す)", HIKARI::Range(0, 240))
    FIELD(int, pierceSettleFrames, 10, "駆け終える所：この F の間の進みが", HIKARI::Range(1, 60))
    FIELD(float, pierceSettlePercent, 1.0f, "…向きを決めてからクリップの終わりまでの道のりのこの割合より小さい F (%)",
          HIKARI::Range(0.01f, 20.0f))
    FIELD(int, pierceFallbackFrames, 40, "クリップの動きが表に無い時：向きを決めてから一定の速さで駆ける長さ (F)",
          HIKARI::Range(1, 600))
    FIELD(float, pierceBodyHitRadius, 1.35f, "駆ける体がプレイヤーに当たる半径 (m。0 で体は当てない。技に 1 回)",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(
        float, pierceBodyHitSideAngle, 60.0f,
        "…体で吹っ飛ばす向きを、駆ける向きからプレイヤーのいる側へ開く角度 (度。0 で駆ける向きへ飛ばし、止まる所に重なる)",
        HIKARI::Range(0.0f, 90.0f))
    FIELD(bool, piercePassThrough, true,
          "駆ける間、プレイヤーとぶつからずに突き抜ける（止まった所で重なれば前へ押し出す）")
    FIELD(float, pierceStopClearance, 0.1f, "…押し出す時に、プレイヤーとの間に空ける距離 (m)",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(bool, pierceComboAfterClip, true,
          "コンボ先へは、クリップを最後まで流してから続ける（切ると攻撃中の終わりで続ける）")
    FIELD(float, piercePartPush, 10.0f, "駆ける体が、足元の場の霧を左右へ割る速さ (m/s。0 で割らない)",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, piercePartRadius, 2.0f, "…割る押しの半径 (m)", HIKARI::Range(0.1f, 6.0f))
    // 刀ごとに、斬る前にプレイヤーの方へ向き直る：刀と刀の間は spinTurnRate で向き直り、当たりの窓の少し前（技の表の
    // 「追尾を止める F」）で向きを止める。クリップの中で体が回る分は、狙いのずれの表の角度だけ体をねじって合わせる
    // （spinAimTwistMax まで）。ねじりは当たりの窓の spinAimTwistLeadFrames F 前から始め、振り始める前に終える（振る間は
    // 向きもねじりも動かさない：振りながら回って見えないように）。
    FIELD(float, spinTurnRate, 240.0f,
          "刀と刀の間にプレイヤーへ向き直る速さ (度/秒。0 で向き直らない：1 刀目の前で決めた向きから、クリップの回り"
          "だけで斬る)",
          HIKARI::Range(0.0f, 3600.0f), HIKARI::Group("回転連撃（最後の刀を刺して場の火を引爆）", false))
    FIELD(float, spinAimTwistMax, 150.0f,
          "狙いのずれでねじる上限 (度。0 でねじらない。刀ごとに、斬る前に体をプレイヤーへねじって合わせる)",
          HIKARI::Range(0.0f, 180.0f))
    FIELD(
        int, spinAimTwistLeadFrames, 60,
        "狙いのずれのねじりを始める、当たりの窓の何 F 前 (F。短いと、ねじり終わる前に振り始めて、回りながら斬って見える)",
        HIKARI::Range(0, 240))
    FIELD(float, spinWindupRate, 0.55f,
          "前隙のクリップを流す速さ（1 で元の速さ。小さいほど振り上げがゆっくりになり、前兆が長く見える）",
          HIKARI::Range(0.2f, 1.0f), HIKARI::Step(0.05f))
    FIELD(int, spinWindupSnapFrames, 8, "…前隙の終わりのこの F は元の速さに戻して、一気に振り出す (F)",
          HIKARI::Range(0, 60))
    FIELD(int, spinLongGapFrames, 60, "刀と刀の間がこの F 以上なら、その間のクリップを速く流して詰める (F)",
          HIKARI::Range(1, 600))
    FIELD(float, spinLongGapRate, 1.8f, "…詰める速さ（1 で詰めない。当たりの窓は元の速さのまま）",
          HIKARI::Range(1.0f, 4.0f), HIKARI::Step(0.05f))
    FIELD(int, spinPlantLeadFrames, 4, "刀が地面に刺さる所：最後の当たりの窓の終わりのこの F 前", HIKARI::Range(0, 60))
    FIELD(int, detonateMaxBlasts, 24, "引爆の爆発の数の上限（刺した所を含む。多ければ大きい団から。0 で引爆しない）",
          HIKARI::Range(0, static_cast<int>(kBossDetonationCapacity)))
    FIELD(float, detonateClusterSize, 2.5f, "燃えている地面を団にまとめる升目の一辺 (m)", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, detonateSpeed, 16.0f, "引爆が刺した所から広がる速さ (m/秒。近い団から爆ぜる)",
          HIKARI::Range(1.0f, 200.0f))
    FIELD(int, detonateMaxPerFrame, 3, "1 F に爆ぜる数の上限（越えた分は次の F へ）", HIKARI::Range(1, 48))
    FIELD(float, detonateRadius, 2.2f, "爆発が当たる半径 (m。団の半径を足す)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, detonatePlantRadius, 1.0f, "刺した所の爆発の団の半径 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(int, detonateDamage, 24, "爆発の威力（0 で当てない）", HIKARI::Range(0, 1000))
    FIELD(float, detonateBlastScale, 0.45f,
          "爆発の芯の火球の大きさ（場の火の域の流体。当たった所の爆発に対する倍。0 で出さない）",
          HIKARI::Range(0.0f, 10.0f),
          HIKARI::Tip("大きくすると、炎の形の無い橙の玉に見えます。爆発の形は detonateEffect の板と粒で出します。"))
    FIELD(HIKARI::VfxAsset, detonateEffect, (HIKARI::VfxAsset{"35a23d13b932a2e450695482b8465110"}),
          "引爆の爆発のエフェクト（閃光・炎の噴き上がり・爆炎・黒い煙・火花。1 つずつ地面から）")
    FIELD(float, detonateEffectScale, 1.0f, "…の大きさ（倍。当たる半径 3 m の団で 1、団が大きいほど大きく）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(HIKARI::VfxAsset, detonateEffectLite, (HIKARI::VfxAsset{"b7c9aa6af4bf2f3681c0b59e998c8817"}),
          "…軽い版（炎・爆炎・黒い煙・火花だけ。detonateEffectFullMax 番目より後の爆発。空なら全部ふつうの版）")
    FIELD(int, detonateEffectFullMax, 8, "ふつうの版で出す爆発の数（刺した所から近い順。残りは軽い版）",
          HIKARI::Range(0, static_cast<int>(kBossDetonationCapacity)),
          HIKARI::Tip("引爆は 1 秒足らずで 20 を超える爆発が重なります。全部ふつうの版にすると、板と粒の描画が"
                      "1 フレームあたり数 ms 重くなります。"))
    FIELD(HIKARI::VfxAsset, detonateFuseEffect, (HIKARI::VfxAsset{"71589fcd318a4ead0e2047c7349e4eb5"}),
          "引爆で、刺した所から遠い団へ地面を走る導火の光のエフェクト（引爆の広がる速さで走り、爆ぜる時に着く。"
          "流体なし。空なら出さない）")
    FIELD(int, detonateFuseCount, 6, "…走らせる本数（遠い団から、向きの離れたものを選ぶ。0 で出さない）",
          HIKARI::Range(0, static_cast<int>(kBossFuseCapacity)))
    FIELD(float, detonateFuseSpread, 25.0f, "…選ぶ団どうしの、刺した所から見た向きの最小の開き (度)",
          HIKARI::Range(0.0f, 180.0f))
    FIELD(float, detonateFuseMinReach, 3.0f, "…これより近い団へは走らせない (m)", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, detonateFuseScale, 1.0f, "…の大きさ（倍）", HIKARI::Range(0.0f, 5.0f))
    FIELD(HIKARI::VfxAsset, spinPillarEffect, (HIKARI::VfxAsset{"9e2e57ac3c3cebfc44b044b5d3f4253c"}),
          "最後の刀を突き立てた瞬間の火柱のエフェクト（地面の閃光・上へ噴く炎の柱・根元の爆炎・黒い煙・火の粉。"
          "流体なし。空なら出さない）")
    FIELD(float, spinPillarScale, 1.0f, "…の大きさ（倍。1 で柱の高さ約 7 m）", HIKARI::Range(0.0f, 5.0f))
    FIELD(
        float, spinVortexForce, 160.0f,
        "回転連撃の間、刀先がボスの周りを回る向きに合わせて、足元の場の霧と場の火を周りへ回す強さ (m/秒²。0 で回さない)",
        HIKARI::Range(0.0f, 500.0f))
    FIELD(float, spinVortexRadius, 4.5f, "…回す輪の半径 (m。刀の届く所のあたり)", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, spinVortexFullRate, 360.0f, "…刀先がこの速さで回ると最も強く回す (度/秒。遅いほど弱い)",
          HIKARI::Range(30.0f, 2000.0f))
    FIELD(float, spinVortexInward, 0.3f, "…回す向きに混ぜる、内へ寄せる割合 (0〜1。渦が外へ散らないように)",
          HIKARI::Range(0.0f, 1.0f))
    NOTE("爆発は吹っ飛ばして燃え移します（距離は技の表の「吹っ飛びの距離 m」。転がりの無敵で抜けられます）。"
         "爆ぜた団の火は消えます。予定は boss.detonation、刺した所は boss.spinCombo（エフェクトが読む）。")
    FIELD(float, fireOrbTurnRate, 90.0f, "火の玉を掲げている間・空に留めている間にプレイヤーへ向き直る速さ (度/秒)",
          HIKARI::Range(0.0f, 720.0f), HIKARI::Group("炎爆（左手の火の玉を空へ放ち、火球を降らせる）", false))
    FIELD(float, fireOrbThrowShare, 0.4f, "叩き落とす所：2 つ目の当たりの窓（振り下ろし）の進み (0〜1)",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("ここで、空に留めた火の玉そのものが落ち始めます（振り下ろす腕に合わせる）。"))
    FIELD(float, fireOrbStartRadius, 0.35f, "火の玉の半径：生まれた時 (m)", HIKARI::Range(0.05f, 5.0f))
    FIELD(float, fireOrbFullRadius, 1.6f, "…空へ放つ時（掲げている間に育つ）(m)", HIKARI::Range(0.05f, 8.0f))
    FIELD(float, fireOrbHandLift, 0.3f, "火の玉を左手のどれだけ上に置くか（半径の分は別に足す。m）",
          HIKARI::Range(-2.0f, 5.0f))
    FIELD(int, fireRainLeadFrames, 170, "空へ放つ所：叩き落とす何 F 前に、掲げた火の玉を空へ放つか",
          HIKARI::Range(1, 600),
          HIKARI::Tip(
              "放ってから叩き落とすまでの間に、小さい火球が降ります。"
              "上る F ＋ 間隔 × 数 ＋ 着弾までの F より長くすると、小さい火球が降りきってから火の玉が落ち始めます。"))
    FIELD(float, fireRainRise, 14.0f, "放った火の玉が空へ上る高さ（放した所から上へ m。上りきると見えなくなる）",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(int, fireRainRiseFrames, 18, "…上りきるまで (F)", HIKARI::Range(1, 120))
    FIELD(int, fireRainCount, 6, "降らせる小さい火球の数（0 で火の玉そのものだけ）", HIKARI::Range(0, 12))
    FIELD(
        int, fireRainIntervalFrames, 18, "小さい火球が空に現れる間隔 (F)", HIKARI::Range(1, 120),
        HIKARI::Tip("火の玉は 1 つ目の当たりの窓（生まれる所）から叩き落とすまでしか空に放てないので、放つ所"
                    "（fireRainLeadFrames）は約 200F までです。間隔を広げる時は、上る F ＋ 間隔 × 数 ＋ 着弾までの F が"
                    "それより短いかを見ます。"))
    FIELD(int, fireRainFallFrames, 44, "小さい火球が空に現れてから着弾するまで (F)", HIKARI::Range(4, 240))
    FIELD(float, fireRainHeight, 15.0f, "火球が空に現れる高さ（着弾する所から上へ m。火の玉そのものも同じ）",
          HIKARI::Range(1.0f, 60.0f))
    FIELD(float, fireRainSlant, 28.0f, "落ちる線の傾き（真上から、ボスの側へ度。火の玉そのものも同じ）",
          HIKARI::Range(0.0f, 80.0f),
          HIKARI::Tip(
              "0 で真上から落ちます。傾けるほど、ボスの方から斜めに落ちて来て、ボスを見ているカメラに長く映ります。"))
    FIELD(float, fireRainScatter, 3.5f, "落ちる所を狙いの周りへ散らす半径 (m)", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Tip("1 つ目は狙いそのもの、後の火球ほど外へ、向きを変えながら散らします。"))
    FIELD(float, fireRainFollow, 1.0f, "狙いの基準（0＝放った時のプレイヤーの足元、1＝それぞれが空に現れる時の足元）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fireRainLead, 0.3f, "プレイヤーの進む先を狙う割合（0＝いまの所、1＝着弾の時に居るはずの所）",
          HIKARI::Range(0.0f, 1.5f))
    FIELD(float, fireRainBallRadius, 0.55f, "小さい火球の半径 (m)", HIKARI::Range(0.05f, 5.0f))
    FIELD(float, fireRainBlastRadius, 1.8f, "小さい火球の着弾が当たる半径 (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, fireRainDamageShare, 0.5f, "小さい火球の威力（技の表の威力に掛ける倍）", HIKARI::Range(0.0f, 2.0f))
    FIELD(int, fireRainMaxHits, 1, "1 回の炎爆で小さい火球が当たる回数の上限（0 で上限なし）", HIKARI::Range(0, 12),
          HIKARI::Tip("上限に達した後の小さい火球は、爆ぜて火を残すだけで当たりません（のけぞっている間に続けて当たる"
                      "のを防ぎます）。転がりで抜けた分は数えません。火の玉そのものは別に当たります。"))
    FIELD(bool, fireRainKnockback, false, "小さい火球でも吹っ飛ばす（切ると、のけぞりだけ）",
          HIKARI::Tip("入れると、小さい火球に当たって倒れている間に、最後の火の玉そのものも当たりやすくなります。"
                      "火の玉そのものは、技の表の吹っ飛びに従います。"))
    FIELD(float, fireRainPoolRadius, 1.4f, "小さい火球の着弾が残す火の半径 (m。0 で残さない)",
          HIKARI::Range(0.0f, 20.0f), HIKARI::Tip("技の表の残す火に「池」がある時だけ残します（燃える時間は表の値）。"))
    FIELD(
        bool, fireRainSpread, true, "小さい火球の着弾でも、火の玉そのものと同じく輪を広げ、放射の火を伸ばす",
        HIKARI::Tip("輪の大きさと広がる速さは技の表の判定サイズ・斬撃速度（大きさは下の倍を掛ける）。広がりきった所の火"
                    "（表の「輪」）と放射の火（表の「放射」）も残します。輪の当たりは、小さい火球の威力の倍と吹っ飛びに"
                    "従います。切ると、小さい火球は池の火だけ残します。"))
    FIELD(float, fireRainRingScale, 0.333f, "…小さい火球の輪の最大半径（火の玉そのものの輪に対する倍）",
          HIKARI::Range(0.0f, 2.0f), HIKARI::Step(0.01f),
          HIKARI::Tip("放射の火もこの半径まで伸びます。既定の 1/3 で、表の判定サイズ 12 m なら 4 m。"))
    FIELD(float, fireRainBlastScale, 0.5f,
          "小さい火球の着弾の芯の火球の大きさ（当たった所の爆発に対する倍。0 で出さない）", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Tip("場の火の域に流体で出る芯です。大きくすると、形の無い黄色い塊が着弾の炎と煙を覆います。"))
    FIELD(float, fireRainShake, 0.35f, "小さい火球の着弾の揺れ（叩きつけの揺れに掛ける倍。0 で揺らさない）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fireOrbMinDistance, 4.0f,
          "火の玉そのものが着弾する所：ボスからの近さの下限 (m。プレイヤーが近くてもここ)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, fireOrbMaxDistance, 16.0f, "…遠さの上限 (m。プレイヤーが遠ければここに落ちる)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(int, fireOrbFlightFrames, 36, "火の玉そのものが落ち始めてから着弾するまで (F)", HIKARI::Range(1, 240))
    FIELD(int, fireOrbPlungeDelayFrames, 30, "火の玉そのものが落ち始めるのを、叩き落とす所から遅らせる (F)",
          HIKARI::Range(0, 240),
          HIKARI::Tip("遅らせた分だけ、プレイヤーへ向き直る間と、空へ放ってから落ちて来るまでの間も延びます。"
                      "落ちる速さ（上の F）は変わりません。"))
    FIELD(float, fireOrbBlastRadius, 3.5f, "火の玉そのものの着弾が当たる半径 (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, fireOrbBlastScale, 1.0f, "…着弾の芯の火球の大きさ（当たった所の爆発に対する倍。0 で出さない）",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(HIKARI::VfxAsset, fireOrbEffect, (HIKARI::VfxAsset{"41f27eac0e97abe25fae936760df3082"}),
          "火の玉そのもののエフェクト（掲げている間と、空へ上る間。空なら出さない）",
          HIKARI::Tip("流体を持たない板と粒だけの資産です（流体の域を増やすと、画面全体の流体の描画が重くなります）。"
                      "根を火の玉の中心に置き、大きさ 1 で半径 1 m として作ってあります。"))
    FIELD(float, fireOrbEffectScale, 1.0f, "火の玉のエフェクトの大きさ（いまの火の玉の半径に掛ける倍）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(
        HIKARI::VfxAsset, fireRainBallEffect, (HIKARI::VfxAsset{"3d45b86a82b3be0c308a73fa838b8dd5"}),
        "小さい火球の落ちるエフェクト（空なら出さない）",
        HIKARI::Tip("流体を持たない資産（芯・炎の頭・後ろへ伸びる炎の筋・黒煙の尾・火の粉）。大きさ 1 で半径 1 m として"
                    "作ってあり、それぞれの半径に合わせて出します。根の X を進む向きに向けて置きます。"))
    FIELD(float, fireRainBallEffectScale, 1.0f, "小さい火球のエフェクトの大きさ（半径に掛ける倍）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(HIKARI::VfxAsset, fireOrbFallEffect, (HIKARI::VfxAsset{"2acc63cc7b414b6f96840c67c83e4265"}),
          "落ちて来る火の玉そのもののエフェクト（空なら出さない）",
          HIKARI::Tip("小さい火球の資産の写しです。後ろへ伸びる炎の筋を半分の大きさで玉のすぐ後ろに置き、炎の尾を玉に"
                      "付いて行かせています（大きくしても筋や炎が玉から離れて二つに見えない）。大きさ 1 で半径 1 m、"
                      "根の X を進む向きに向けて置きます。"))
    FIELD(float, fireOrbFallEffectScale, 1.3f, "落ちて来る火の玉そのもののエフェクトの大きさ（火の玉の半径に掛ける倍）",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Tip("見た目だけです。当たる範囲は fireOrbBlastRadius。"))
    FIELD(HIKARI::VfxAsset, fireRainImpactEffect, (HIKARI::VfxAsset{"3fa65d446b471876969568b4509a1610"}),
          "着弾の爆発のエフェクト（小さい火球と火の玉そのもので同じ資産。空なら出さない）",
          HIKARI::Tip(
              "流体を持たない資産（閃光・炎の冠・噴き上がる火・黒煙）。大きさ 1 で当たる半径 2 m として作ってあり、"
              "それぞれの当たる半径に合わせて出します。芯の火球は場の火の域に流体で出ます。"))
    FIELD(float, fireRainImpactScale, 1.0f, "着弾の爆発のエフェクトの大きさ（当たる半径に合わせた大きさに掛ける倍）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(HIKARI::VfxAsset, fireRainLaunchEffect, (HIKARI::VfxAsset{"20d48b4072bf7f11fe8ff4269fed064b"}),
          "空へ放つ時と、小さい火球が空に現れる時の光のエフェクト（空なら出さない）")
    FIELD(float, fireRainLaunchScale, 1.0f, "…放つ時の大きさ（火の玉の半径に掛ける倍）", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, fireRainPopScale, 0.6f, "…小さい火球が空に現れる時の大きさ（火の玉の半径に掛ける倍。0 で出さない）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(HIKARI::VfxAsset, fireOrbRingEffect, (HIKARI::VfxAsset{"c45f37e8955d45dc73999f90546f0a86"}),
          "火の玉そのものの着弾の輪のエフェクト（空なら輪の ringFireEffect）",
          HIKARI::Tip(
              "着弾の時は場の火の域がもう出ているので、輪は流体を持たない軽い版"
              "（BossShockRingFireLite：輪の線と炎の板だけ）にしてあります。流体の輪にすると、着弾の間の 1 フレームが"
              "約 4 ms 重くなります。"))
    FIELD(int, fireOrbRadialCount, 8, "表の残す火「放射」の線の本数", HIKARI::Range(1, 24))
    NOTE(
        "威力・被弾・吹っ飛びの距離は技の表の炎爆の行（小さい火球は威力だけ倍を掛ける）。輪の最大半径は判定サイズ、"
        "広がる速さは斬撃速度。ボスの向きを止めるのは叩き落とす「追尾を止める F」前。場の火は表の「残す火」（池＝着弾した"
        "所、輪＝広がりきった所、放射＝輪と一緒に外へ伸びる線。小さい火球の着弾も fireRainSpread なら輪と放射を出す）。地面に範囲の印は"
        "出しません。様子は boss.fireOrb（エフェクトが読む）。")
    FIELD(bool, gourdReadEnabled, true, "ヒョウタンの読みを使う（全体の入・切）",
          HIKARI::Group("ヒョウタンの読み（転がる癖）", false))
    NOTE("同じ側へ転がる癖があれば、横の剣気をその側へ寄せる。ログ [Boss] GourdLean。")
    // 横の剣気の寄せ：最近 gourdLeanRolls 回のローリングのうち（gourdLeanMinRolls 回以上数えてから）、ボスから見て
    // 左か右が gourdLeanAtLeastPercent % 以上なら、横の剣気の向きをその側へ gourdLeanMeters m（プレイヤーの所で。
    // gourdLeanMaxDegrees 度まで）寄せる。
    FIELD(bool, gourdLeanEnabled, true, "同じ側へ転がる癖があれば、横の剣気をその側へ寄せる")
    FIELD(int, gourdLeanRolls, 6, "転がる癖：最近の何回を見るか", HIKARI::Range(1, 16))
    FIELD(int, gourdLeanMinRolls, 3, "転がる癖：少なくとも何回数えてから", HIKARI::Range(1, 16))
    FIELD(float, gourdLeanAtLeastPercent, 60.0f, "転がる癖：左か右がこの割合以上 (%)", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, gourdLeanMeters, 2.0f, "寄せる幅（プレイヤーの所で、m）", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, gourdLeanMaxDegrees, 15.0f, "寄せる角度の上限 (度)", HIKARI::Range(0.0f, 45.0f))
    // 剣の線（付け根と長さ）。斬撃の煙・剣先のエフェクト・刀光が同じ線を使う。付け根は、骨格の体の刀をまだ読めて
    // いない間の休めの構えだけが使う（ほかはクリップの刀か見えている刀の骨）。
    // 体の倍率どおり（5 m の体の 1.35 倍）。
    FIELD(HIKARI::Vec3, swordShoulder, (HIKARI::Vec3{-1.44315f, 4.00275f, 0.313875f}),
          "剣を持つ肩の位置（体の足元から、局所 m）", HIKARI::Group("剣と斬撃の出方", false))
    // 剣の長さと剣先の霞（当たりの線は握りから swordLength＋swordHazeLength）。見える刀
    // （BossBody.bodySwordVisibleLength）に合わせる。
    FIELD(float, swordLength, 4.59f, "剣の長さ (m)", HIKARI::Range(0.1f, 20.0f))
    FIELD(float, swordHazeLength, 0.6075f, "剣先の霞の長さ (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, waveForward, 1.324f, "斬撃を放つ位置：体の前 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, waveMinHeight, 0.941f, "斬撃を放つ高さ 最低 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, waveMaxHeight, 2.788f, "斬撃を放つ高さ 最高 (m、跳んだ高さを足す)", HIKARI::Range(0.0f, 10.0f))
    // 斬撃を、振った刀に合わせて放つ：刀が正面を斬った部分（振りのこの割合から先）で、剣先が前へ一番出た所を
    // 過ぎた tick に、その時の刃の waveBladeShare の所（0＝付け根、1＝剣先）から、刀の線が掃いた面の向きで放つ。
    // 偽なら、振り抜いた tick に体の正面から放つ。
    FIELD(bool, waveFromBlade, true, "斬撃を、振った刀の通った所・面・時に合わせて放つ")
    FIELD(float, waveCutShare, 0.5f, "…刀が正面を斬る部分の始まり（振りの長さに対する割合）",
          HIKARI::Range(0.0f, 0.95f))
    FIELD(float, waveBladeShare, 0.5f, "…斬撃の中心を置く刃の位置（0 は付け根、1 は剣先）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, wavePlaneMatch, 1.0f, "…三日月の向きを、刀が斬った面へ合わせる割合（0 は前の向き）",
          HIKARI::Range(0.0f, 1.0f))
    NOTE("合わせて放つ時：振りの後ろの部分で、剣先がボスの前へ一番出た所を過ぎた瞬間に放ちます（振り抜くより"
         "数 F 早い）。放つ所は、その時の刃の上の点（体の前 waveForward より手前には出さず、高さは最低〜最高に"
         "切り詰める）。三日月の向きは、刀の線が掃いた面に合わせます（斜めに斬れば斜めの三日月）。"
         "切ると、振り抜いた瞬間に体の正面から、剣先の最初と最後を結ぶ向きで放ちます。")
    FIELD(int, waveGrowFrames, 8, "放った斬撃が判定サイズまで伸びる長さ (F)", HIKARI::Range(1, 120))
    FIELD(float, knifeHeight, 4.70475f, "ナイフを投げる高さ (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, knifeForward, 1.56735f, "ナイフを投げる位置：体の前 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, knifeSpreadDegrees, 14.0f, "ナイフの扇の間隔 (度)", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, knifeWidth, 0.3f, "ナイフの当たりの幅 (m)", HIKARI::Range(0.01f, 5.0f))
    FIELD(float, knifeThickness, 0.2f, "ナイフの当たりの厚み (m)", HIKARI::Range(0.01f, 5.0f))
    FIELD(float, playerHitLow, -0.46f, "プレイヤーの当たり：下端（原点から m）", HIKARI::Range(-5.0f, 5.0f))
    FIELD(float, playerHitHigh, 1.06f, "プレイヤーの当たり：上端（原点から m）", HIKARI::Range(-5.0f, 5.0f))
    FIELD(float, playerHitRadius, 0.49f, "プレイヤーの当たり：半径 (m)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, playerAimHeight, 0.15f, "狙う高さ（プレイヤーの原点から m）", HIKARI::Range(-5.0f, 5.0f))
    FIELD(float, residuePerTwoMeters, 10.0f, "斬撃が 2 m 進むごとに残す煙", HIKARI::Range(0.0f, 1000.0f),
          HIKARI::Group("残る煙（場の霧へ入れる）", false))
    FIELD(float, knifeEndResidueScale, 0.5f, "ナイフが消えた所に残す煙（斬撃の何倍）", HIKARI::Range(0.0f, 10.0f))
    // ナイフ・霧の弾が飛んだ跡に残す煙（2 m 進むごと）と、その 1 点の半径 (m)。弾の高さではなく、
    // 弾の真下の地面近くへ入れる（弾の高さへ残すと、ボスとプレイヤーの間に霧の腕が残って視界を塞ぐ）。
    // knifeTrailJitter は、入れる所を左右へ振る幅 (m)。量も進むにつれて強弱させる（まっすぐで一様な白い帯にしない）。
    FIELD(float, knifeTrailResidue, 2.0f, "ナイフ・霧の弾が 2 m 進むごとに、真下の地面近くへ残す煙（1 発ぶん）",
          HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, knifeTrailRadius, 1.6f, "…その 1 点の半径 (m。0 は残さない)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, knifeTrailJitter, 0.9f, "…入れる所を左右へ振る幅 (m。0 はまっすぐな帯)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, bossResidue, 3.0f, "ボスが動いた跡に残す煙（1 回ぶん）", HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, bossResidueStep, 1.2f, "…この距離動くごと (m)", HIKARI::Range(0.1f, 100.0f))
    FIELD(float, swingSmoke, 6.0f, "剣の一振りが描く煙（仮）", HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, kamaeSmoke, 2.0f, "構えで剣先に集まる煙（仮）", HIKARI::Range(0.0f, 1000.0f))
    FIELD(int, kamaeSmokeFrames, 15, "構えの煙を出す長さ (F)", HIKARI::Range(1, 120))
    NOTE("斬撃の残り煙は、刃が通り過ぎた後ろの地面近くへ、進む向きに直交する横線で入れます（吸える霧）。"
         "斬撃そのものの見た目はエフェクトです。")
    FIELD(float, waveSmokeRadius, 1.2f, "斬撃の残り煙の 1 点の半径 (m)", HIKARI::Range(0.05f, 10.0f))
    FIELD(float, waveResidueLag, 5.0f, "残り煙を入れる位置（刃の何 m 後ろか。斬撃のエフェクトの域より後ろにする）",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, waveResidueHeight, 0.7f, "残り煙を入れる高さの上限（地面から m）", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, waveResidueStep, 2.5f, "残り煙の横線を置く間隔（斬撃が進む m ごとに 1 本）", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, waveResidueBarShare, 0.8f, "…横線の長さ（斬撃の幅に対する割合。横線ごとに 0.8〜1.1 倍ばらつく）",
          HIKARI::Range(0.05f, 2.0f))
    FIELD(float, waveResidueShift, 0.8f, "…横線の中心を左右へずらす幅 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, waveSmokeSink, 1.5f, "残り煙が下へ落ちる速さ (m/秒)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, swordSmokeRadius, 0.7155f, "剣が煙を入れる半径 (m)", HIKARI::Range(0.05f, 10.0f))
    FIELD(float, depositRadius, 1.5f, "斬撃が消えた所の煙の半径 (m)", HIKARI::Range(0.05f, 10.0f))
    FIELD(float, depositHeight, 0.6f, "残す煙の高さ（地面から m）", HIKARI::Range(0.0f, 5.0f))
    FIELD(int, depositFrames, 24, "消えた所の煙を出し切る長さ (F)", HIKARI::Range(1, 600))
    // 爆発の跡に残す吸える煙（爆発の大きさ 1 の時の量と半径。量は大きさに、半径は大きさの平方根に比例する。
    // 爆発の炎と光が消えるまで待ってから、少しずつ出す）。
    FIELD(float, blastFogSmoke, 12.0f, "爆発の跡に残す煙（爆発の大きさ 1 あたり。0 は残さない）",
          HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, blastFogRadius, 1.2f, "…その半径 (m。爆発の大きさ 1 の時)", HIKARI::Range(0.05f, 10.0f))
    FIELD(int, blastFogDelayFrames, 30, "…爆発から出し始めるまで (F。爆発の炎と光が消えてから出す)",
          HIKARI::Range(0, 600))
    FIELD(int, blastFogFrames, 40, "…出し切る長さ (F)", HIKARI::Range(1, 600))
    FIELD(float, bodySmokeRadius, 1.3f, "ボスの通った跡の煙の半径 (m)", HIKARI::Range(0.05f, 10.0f))
    // 場の火が体をよける大きさ（火の域にだけ効く障害物。半径 0 でよけない）。
    FIELD(float, fireObstacleRadius, 1.38375f, "場の火が体をよける半径 (m。0 でよけない)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, fireObstacleHeight, 6.75f, "場の火が体をよける高さ (m)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, waveAbsorbSmoke, 25.0f, "吸い込み：斬撃 1 つを吸った時にヒョウタンへ入る煙",
          HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, knifeAbsorbSmoke, 6.0f, "吸い込み：ナイフ 1 本を吸った時にヒョウタンへ入る煙",
          HIKARI::Range(0.0f, 1000.0f))
    NOTE("煙の単位はヒョウタンの煙と同じ。場の霧の量への換算はヒョウタンの「霧の量の換算」を使います。"
         "残った煙は場の霧に混ざるので、ヒョウタンの吸い込みでそのまま吸えます。")
    // 手応え：斬撃・霧の弾を放った瞬間。カメラを小さく打ち込む：視野角を一瞬狭め（負で狭まる）、小さく
    // 揺らし、パッドを短く振るわせる。放った所がプレイヤーから releaseCameraNear (m) より遠いと弱まり、
    // releaseCameraRange (m) で 0 になる。霧の弾（ナイフ）は releaseKnifeScale 倍。時間は止めない。
    FIELD(float, releaseCameraAmplitude, 0.016f, "カメラの揺れ幅 (m、0 は揺らさない)", HIKARI::Range(0.0f, 0.5f),
          HIKARI::Group("手応え：斬撃・霧の弾を放った瞬間のカメラ", false))
    FIELD(float, releaseCameraFov, -1.4f, "視野角の打ち込み (度。負で狭まり、0 は無効)", HIKARI::Range(-10.0f, 10.0f))
    FIELD(int, releaseCameraFrames, 9, "カメラが戻るまで (F、0 は無効)", HIKARI::Range(0, 120))
    FIELD(float, releaseCameraFrequency, 26.0f, "揺れの周波数 (Hz)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, releaseCameraNear, 6.0f, "この距離 (m) より近くで放った時は、そのままの強さ",
          HIKARI::Range(0.0f, 100.0f))
    FIELD(float, releaseCameraRange, 30.0f, "この距離 (m) で 0 になるように弱める", HIKARI::Range(0.1f, 200.0f))
    FIELD(float, releaseKnifeScale, 0.5f, "霧の弾（ナイフ）の時の強さ（倍）", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, releaseRumble, 0.4f, "パッドの振動 (0〜1、0 は無効)", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, releaseRumbleFrames, 5, "振動の長さ (F、0 は無効)", HIKARI::Range(0, 120))
    // 見た目：飛ぶ斬撃（自前の流体域を持つ三日月の霧。局所 +X が飛ぶ向き、刃は局所 XY 面）
    FIELD(HIKARI::VfxAsset, slashEffect, (HIKARI::VfxAsset{"6e539e255514847188410bf7c2d81a0c"}),
          "飛ぶ斬撃のエフェクト（三日月の霧。自前の流体域を持つ）",
          HIKARI::Group("見た目（霞の色とエフェクト）", false))
    FIELD(float, slashEffectWidth, 11.0f, "斬撃のエフェクトが作られている幅 (m。判定サイズ ÷ これ が大きさの倍率)",
          HIKARI::Range(0.5f, 50.0f))
    FIELD(float, slashFadeSeconds, 0.25f, "斬撃が消えた後、霧が消えるまで飛ばし続ける時間 (秒)",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, slashImpactSeconds, 0.2f, "当たった瞬間に刃が砕けて散る時間 (秒)", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, slashHitSpeedScale, 0.15f, "当たった後の霧が進む速さ（元の速さに対する割合。小さいほどその場で散る）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, slashGlowFadeSeconds, 0.1f, "刃が消える・当たる時に、光る刃口や炎の層が縮んで消えるまでの時間 (秒)",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, slashEdgeOnHideDegrees, 10.0f,
          "飛んで来る刃を正面から見る時、刃の芯の線と面に貼った層を消す角度 (度。視線と飛ぶ向きの間がこれ以下で 0。"
          "正面では芯の線が 1 本に潰れ、加算で白い筋になって画面を貫くため)",
          HIKARI::Range(0.0f, 45.0f))
    FIELD(float, slashEdgeOnFullDegrees, 30.0f, "…この角度 (度) 以上はそのままの明るさ（間はなめらかに薄くする）",
          HIKARI::Range(0.0f, 90.0f))
    NOTE("斬撃の霧の濃さ・色・光り方・尾の長さは、エフェクト BossSlashWave の Blade Domain と各層で調整します。"
         "同時に見せる斬撃は 2 つまで（流体域の枠）で、その間は砲撃の炎の枠が同じ数だけ減ります。")
    FIELD(HIKARI::VfxAsset, mistBlastEffect, (HIKARI::VfxAsset{"c7a41d6be2f0483a9d15b0e36f7a2c18"}),
          "霞の刃が当たった所のエフェクト（青白い光と火花。空なら炎の刃と同じ）")
    FIELD(float, wavePartPush, 8.0f, "飛ぶ斬撃が、真下の場の霧を左右へ割る速さ (m/s。0 で割らない)",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, wavePartRadius, 1.5f, "…割る押しの半径 (m)", HIKARI::Range(0.1f, 6.0f))
    FIELD(HIKARI::VfxAsset, slashSmokeEffect, (HIKARI::VfxAsset{"a86e3e830ef54289e4dd42a4ef0a6100"}),
          "火を残さない斬撃のエフェクト（煙の刃。空なら炎の刃で出す）")
    // 見た目：火を残す技の間、剣が燃える（出す前の構えから、火を残す技だと見分けられる）
    FIELD(float, bladeLitEmber, 2.5f, "火を残す技の間の、剣先の熾火の強さ (倍)", HIKARI::Range(0.0f, 20.0f))
    FIELD(HIKARI::Color3, bladeLitColor, (HIKARI::Color3{1.0f, 0.45f, 0.14f}), "…剣先の霞の色")
    FIELD(int, allFireFromPhase, 2,
          "このフェーズから、全部の攻撃（剣・剣気・ナイフ・輪）を火にする（見た目と、当たるとプレイヤーが燃える）。"
          "地面に残す火は表の「残す火」のまま (0 で切る)",
          HIKARI::Range(0, 9))
    FIELD(float, igniteFlashRadius, 0.7f, "剣に火が付く瞬間の火球の半径 (m。0 は出さない)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, hitBlastRadius, 1.1f, "当たった所の火球・煙の塊の半径 (m)", HIKARI::Range(0.1f, 10.0f))
    NOTE("火を残す技（技の表の「残す火」）は、出す前から剣が燃え、斬撃は炎の刃になります。"
         "残さない技は、剣は霞のまま、斬撃は暗い煙の刃です（allFireFromPhase 以上のフェーズでは、残さない技も炎の刃）。"
         "剣の炎・当たった所の火球・煙の塊は、場の火の域（ArenaFireField）の流体です。")
    FIELD(HIKARI::VfxAsset, blastEffect, (HIKARI::VfxAsset{"bd16110e0b1bf90ce62d5502eb61c0d3"}),
          "当たった所の爆発のエフェクト（光・火花・爆炎）")
    FIELD(HIKARI::VfxAsset, fireHitEffect, (HIKARI::VfxAsset{"b0e523d7675b2f4320b92d7f1b0cda12"}),
          "火の刃がプレイヤーに当たった所の火花（攻撃の向きへ飛ぶ。体を突き抜ける炎は BurnField の jet の項目）")
    // 当たった刃を長く残すと、薄い域の炎が板のように広がって画面を塞ぐ。
    FIELD(float, slashHitFadeSeconds, 0.07f, "当たった斬撃の炎を消すまでの時間 (秒。爆発の光に隠してすぐ消す)",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, blastPush, 9.0f, "爆発が足元の霧を外へ押す速さ (m/秒、0 は無効)", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, blastPushRadius, 3.0f, "爆発が霧を押す半径 (m)", HIKARI::Range(0.1f, 50.0f))
    FIELD(float, knifeBlastScale, 0.4f, "ナイフが当たった時の爆発の大きさ（斬撃に対する倍率）",
          HIKARI::Range(0.0f, 2.0f))
    NOTE(
        "斬撃・ナイフ・剣が当たると、足元の霧を地面に沿って押し出します。光・火花・爆炎の形は BossSlashBurst で調整します。")
    FIELD(HIKARI::VfxAsset, swordEffect, (HIKARI::VfxAsset{"353886750fe7c2c7f8939f18e5df6b31"}),
          "剣先の霞・ナイフの尾のエフェクト（流体注入）")
    FIELD(HIKARI::Color3, hazeColor, (HIKARI::Color3{0.62f, 0.82f, 1.0f}),
          "剣先の霞・ナイフの尾の色（霞の刃と同じ青白。火を残す技の間は bladeLitColor）")
    FIELD(float, swordEffectAmount, 0.3f, "振っている剣の霞の濃さ（倍）", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, kamaeEffectAmount, 0.15f, "構えで剣先に集まる霞の濃さ（倍）", HIKARI::Range(0.0f, 20.0f))
    // 剣先の火の粉の光の大きさ（倍）。構えの合図。煙と違って場に残らない。
    FIELD(float, swordEmberScale, 1.0f, "振っている剣先の火の粉の光の大きさ（倍、0 は出さない）",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, kamaeEmberScale, 0.6f, "構えで剣先に灯る火の粉の光の大きさ（倍）", HIKARI::Range(0.0f, 10.0f))
    NOTE("剣先の霞（煙）は場の霧に入って残ります。濃くすると技のたびにボスの頭上へ溜まり、長く戦うと視界を塞ぎます。"
         "構えを目立たせたい時は、煙ではなく火の粉の光を大きくします。")
    FIELD(float, knifeEffectAmount, 0.8f, "ナイフの尾の霞の濃さ（倍）", HIKARI::Range(0.0f, 20.0f))
    // 見た目：投げナイフそのもの（刃と光点。局所 +X が飛ぶ向き。流体域は使わない）
    FIELD(HIKARI::VfxAsset, knifeEffect, (HIKARI::VfxAsset{"26fa37413fbcc48cc52d0605225433bb"}),
          "投げナイフのエフェクト（刃と光点）")
    FIELD(bool, knifeMistBullet, false, "投げナイフを霧の弾にする（刃と尾を出さず、下の本体のエフェクトを飛ばす）")
    // 資産の局所 +X が飛ぶ向き。入力は input.fly と input.glow。
    FIELD(HIKARI::VfxAsset, mistShotEffect, (HIKARI::VfxAsset{"575bd3cb4f236a63437967fe0946b5a3"}),
          "霧の弾の本体のエフェクト（弾に付いて動く細かい流体域：尾の煙・頭の光・軌跡の帯・熱の揺らぎ）")
    FIELD(float, mistShotScale, 1.0f, "…弾の大きさ（倍）", HIKARI::Range(0.1f, 10.0f))
    FIELD(float, mistShotFadeSeconds, 0.45f, "…弾が消えた後に、尾の煙が残る時間 (秒)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, mistShotGlowFadeSeconds, 0.1f, "…弾が消えた後に、芯の光が消えるまで (秒)", HIKARI::Range(0.01f, 5.0f))
    FIELD(float, swingPushForce, 0.0f,
          "振りで場の霧を揺らす力（m/s²。当たりの窓の間、刃が進む向きへ押す。0 は押さない）",
          HIKARI::Range(0.0f, 400.0f))
    FIELD(float, swingPushRadius, 2.0f, "…力が届く半径 (m)", HIKARI::Range(0.1f, 10.0f))
    FIELD(HIKARI::VfxAsset, ringEffect, (HIKARI::VfxAsset{"cbffd59dc133951894e126d8243b0fd2"}),
          "回し蹴りの霞の輪のエフェクト（広がる炎の輪。自前の流体域を持つ）")
    // …火を残す技の輪（フェーズ 2）のエフェクト。空なら ringEffect。入力の契約は ringEffect と同じ。
    FIELD(HIKARI::VfxAsset, ringFireEffect, {}, "…火を残す技（フェーズ 2）の輪のエフェクト（空なら上と同じ）")
    FIELD(float, ringEffectRadius, 9.0f, "…エフェクトが作られている半径 (m。輪の半径 ÷ これ が大きさの倍率)",
          HIKARI::Range(0.5f, 50.0f))
    FIELD(float, ringFadeSeconds, 0.35f, "…輪が消えた後、輪の線と光が消えるまでの時間 (秒)", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, ringSmokeSeconds, 0.7f,
          "…輪が消えた後、霞・炎が薄れ切るまでエフェクトを残す時間 (秒。短いと残った霞が急に消える)",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, ringHeight, 0.6f, "…輪の高さ（地面から m）", HIKARI::Range(0.0f, 10.0f))
    NOTE("炎の輪は流体域を 1 つ使います。回し蹴りの間は、砲撃の炎の枠がその分だけ減ります。"
         "炎・煙の濃さや色は、エフェクト BossKickRing の Fire Domain と各層で調整します。")
    FIELD(float, ringBurstScale, 0.6f, "回し蹴りの足元の爆ぜの大きさ（当たった所の爆発の倍率）",
          HIKARI::Range(0.0f, 5.0f))
    FIELD(float, ringPush, 6.0f, "霞の輪が足元の霧を外へ押す速さ (m/秒、0 は押さない)", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, ringPushRadius, 1.2f, "…押す 1 点の半径 (m)", HIKARI::Range(0.1f, 20.0f))
    FIELD(HIKARI::VfxAsset, burstEffect, {},
          "範囲爆発：叩きつけの爆発のエフェクト（火。剣が燃えている技で出す。自前の流体域を持つ）")
    FIELD(HIKARI::VfxAsset, burstMistEffect, {}, "…霞の爆発（剣が燃えていない技で出す。空なら火と同じ）")
    FIELD(float, burstScale, 1.0f, "…爆発の大きさ（倍）", HIKARI::Range(0.1f, 5.0f))
    FIELD(float, crossBurstScale, 0.6f,
          "…火の剣気が狙った所で爆ぜる時の爆発の大きさ（叩きつけの爆発に対する倍率。0 は小さな爆発）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, burstPush, 14.0f, "…爆発が足元の霧を外へ押す速さ (m/秒、0 は押さない)", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, burstPushRadius, 6.0f, "…押しが届く半径 (m)", HIKARI::Range(0.1f, 50.0f))
    FIELD(float, burstCameraAmplitude, 0.12f, "…爆発の瞬間のカメラの揺れ幅 (m、0 は揺らさない)",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(int, burstCameraFrames, 18, "…揺れの長さ (F)", HIKARI::Range(0, 120))
    FIELD(float, burstCameraFrequency, 20.0f, "…揺れの周波数 (Hz)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, burstRumbleLow, 0.8f, "…パッドの振動：重いモーター (0〜1)", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, burstRumbleHigh, 0.5f, "…パッドの振動：軽いモーター (0〜1)", HIKARI::Range(0.0f, 1.0f))
    FIELD(int, burstRumbleFrames, 14, "…振動の長さ (F、0 は無効)", HIKARI::Range(0, 120))
    FIELD(float, burstBlurShutter, 330.0f, "…爆発の瞬間の動きのぼかし：シャッター角 (度、0 は無効)",
          HIKARI::Range(0.0f, 360.0f))
    FIELD(float, burstBlurPixels, 44.0f, "…ぼかしの長さの上限 (1080p の画素)", HIKARI::Range(0.0f, 64.0f))
    FIELD(int, burstBlurFrames, 16, "…ぼかしが戻るまで (F)", HIKARI::Range(0, 120))
    NOTE("叩きつけの爆発は、見えている左手の真下の地面から出ます。2 つとも空のシーンでは、小さな爆ぜです。"
         "炎・煙・光・火花の形は、エフェクト BossBurstFire／BossBurstMist の層で調整します。")
    NOTE("飛ぶ斬撃が通った跡の残り煙は、エフェクトではなく場の霧の域へ直接入れます（Emit。域は増やしません）。")
    FIELD(std::string, testMove, {}, "試す技（行の名前。空は使わない）",
          HIKARI::Group("確かめ用（正式シーンでは使わない）", false))
    FIELD(bool, testSequence, false, "表の技を順番に全部出す")
    FIELD(bool, testLoop, false, "最後まで出したら最初から")
    FIELD(int, testStartFrames, 60, "最初の技までの待ち (F)", HIKARI::Range(0, 7200))
    FIELD(int, testGapFrames, 40, "技と技の間の待ち (F)", HIKARI::Range(0, 7200))
    FIELD(bool, testHoldStill, false, "待機中に横歩きしない")
    FIELD(bool, testChain, false, "試す技のコンボ先（表の最初の行）へ続ける（コンボの最大の数まで）")
    FIELD(int, testDamageAtFrame, -1, "ボスに確かめのダメージを入れる F（-1 は使わない）", HIKARI::Range(-1, 72000))
    FIELD(float, testDamageAmount, 40.0f, "確かめのダメージの量", HIKARI::Range(0.0f, 100000.0f))
    FIELD(int, testDamageRepeatFrames, 0, "確かめのダメージの間隔 (F、0 は 1 回)", HIKARI::Range(0, 7200))
    FIELD(int, testDamageRepeatCount, 1, "確かめのダメージの回数", HIKARI::Range(1, 7200))
    FIELD(int, traceEveryFrames, 0, "状態をログに出す間隔 (F、0 は出さない)", HIKARI::Range(0, 7200))
    FIELD(int, randomSeed, 7, "乱数の種（移動・浮遊・溜め・技の変化など）", HIKARI::Range(0, 1000000))
    // 間合いの計測（BossReachProbe）：剣の技が当たる距離 × 角度を記録に出す。
    FIELD(bool, reachProbe, false, "剣の技が当たる間合い（距離 × 角度）を測って記録に出す（始めに 1 度）")
    FIELD(float, reachProbeDistanceMin, 1.0f, "間合いの計測：近い端 (m)", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, reachProbeDistanceMax, 10.0f, "間合いの計測：遠い端 (m)", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, reachProbeDistanceStep, 0.25f, "間合いの計測：距離の刻み (m)", HIKARI::Range(0.05f, 5.0f))
    FIELD(int, reachProbeAngleStep, 10, "間合いの計測：角度の刻み (度)", HIKARI::Range(1, 90))
    // HUD などが読めるよう、HP と最大 HP などをゲーム全体の値（Params）へ毎フレーム書く。
    void Update(float deltaTime) override;
};

} // namespace Project_TD2_2
