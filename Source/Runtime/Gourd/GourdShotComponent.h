#pragma once

#include <array>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/VfxTypes.h"
#include "GourdFeedback.h"

namespace Project_TD2_2 {

// 弾の枠。空きが無い間は、煙もスタミナも使わずに撃つのを待つ。
inline constexpr size_t kGourdProjectileCapacity = 8;
inline constexpr size_t kGourdGroundPushCapacity = 8;
inline constexpr size_t kGourdBurstCapacity = 8;
inline constexpr size_t kGourdFogDepositCapacity = 12;
inline constexpr size_t kGourdFireZoneCapacity = 12;
// 同時に残す一度きりの炎の域の枠。流体域は 1 フレームに 6 個まで（均衡画質）で、場の霧が 1 つ使う。
// 砲撃の域（砲口・命中・弾）は合わせて kGourdShotDomainBudget 個までにし、新しい域を出す前に古いものから止める。
// 止めた域も、そのフレームの間は数に入るので、上限より 1 つ少なくしておく。
inline constexpr size_t kGourdMuzzleLiveCapacity = 1;
inline constexpr size_t kGourdImpactLiveCapacity = 2;
inline constexpr size_t kGourdShotDomainBudget = 4;

enum class GourdShotPhase { Idle, Windup, Recovery };

// 撃てない理由。値はログの reason= にそのまま出る。
enum class GourdShotBlock { None = 0, NoStamina = 1, NoSmoke = 2, NoProjectileSlot = 3 };

struct GourdProjectile {
    bool active = false;
    // 次の描画更新まで、終了した弾の枠を予約しておく。
    bool waitingForVisualUpdate = false;
    uint64_t id = 0;
    uint64_t spawnedTick = 0;
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 direction{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectObjectHandle ignoredPlayer{};
    float distance = 0.0f;
    float speed = 0.0f;
    float radius = 0.0f;
    float densityScale = 1.0f;
    // 押して最初の 1 発（押し続けの連射の 2 発目からは false）。命中の手応えを強める（GourdShot.leadHit〜）。
    bool lead = false;
    // 火弾（ヒョウタンが火弾の状態の間に撃った弾）。発射の瞬間に決め、飛んでいる間に状態が切れても火弾のまま。
    // 威力に GourdShot.fireShotDamageScale を掛け、見た目もこの印を読む。
    bool fire = false;
    // 発射した高さ（地面から）。負は地面が見つからなかった。足元の霧を割る位置に使う。
    float groundClearance = -1.0f;
    // 目覚めた弾（最終段階の砲撃）：遠くまで同じ速さで飛び、的を追う。発射の瞬間に決める。
    bool awakened = false;
    // 追う的（狙った物体。無ければ追わない）と、その物体の位置から狙う点へのずれ。
    HIKARI::GameProjectObjectHandle homing{};
    HIKARI::GameProjectFloat3 homingOffset{};
    // 炎の域。当たった後も閃きと冷却の数 F だけ残し、枠を再利用する時は古い域を先に止める。
    HIKARI::GameProjectVfxPlaybackHandle shell{};
    HIKARI::GameProjectVfxPlaybackHandle staleShell{};
    int flashFramesLeft = 0;
    int fadeFramesLeft = 0;
};

// 弾が爆ぜた点の足元で、霧を外へ押し広げる予約。規則（固定 tick）が積み、表現（描画フレーム）が提出して消す。
struct GourdGroundPush {
    bool pending = false;
    // 爆ぜた高さが地面から離れるほど弱める割合（0〜1）。
    float scale = 0.0f;
    HIKARI::GameProjectFloat3 position{};
};

// 一度だけ鳴らすエフェクトの種類。砲口と、火弾の状態の始まりの合図は砲口の枠を、命中は命中の枠を使う
// （合図のために流体域の枠を増やさない）。
enum class GourdBurstKind { Muzzle, Impact, FireStart };

// 一度だけ鳴らすエフェクトの予約。規則（固定 tick）が積み、表現（描画フレーム）が再生して消す。
struct GourdShotBurst {
    bool pending = false;
    GourdBurstKind kind = GourdBurstKind::Impact;
    // 火弾の発射・命中（火弾用の資産と倍率で出す）。
    bool fire = false;
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 direction{0.0f, 1.0f, 0.0f};
    // 資産ごとの倍率（muzzleScale など）に掛ける割合（射程端の命中は小さい）。
    float scale = 1.0f;
    // 目覚めた砲撃の発射・命中（目覚めた砲撃の資産で出し、粒子の爆風を重ねる）。
    bool awakened = false;
    // 流体の域を持つ資産も出すか（大蛇への命中は、大蛇の煙の域の中で炎を噴かせるので、粒子の爆風だけにする）。
    bool domain = true;
    // 的の頭に当たった命中か（命中の閃きを強める）。
    bool head = false;
};

// 目覚めたひょうたんの全画面の効果（GourdAwakenFx）の、描画の側の状態。
struct GourdAwakenFxState {
    // 見た数（撃った数・目覚めた合図・命中）。
    uint64_t shotsSeen = 0;
    uint32_t igniteSeen = 0;
    uint32_t impactSeen = 0;
    // 口から広がる輪・閃き・流れの一拍：始まってからの秒（負は無し）と強さ。
    float pulseAge = -1.0f;
    float pulseScale = 0.0f;
    // 命中の輪：始まってからの秒（負は無し）。
    float impactAge = -1.0f;
    // 撃った後に陽炎が強まっている分（0〜1。引いて行く）、いまの寄り、すぼまる輪の時計 (秒)。
    float heat = 0.0f;
    float pull = 0.0f;
    float gatherClock = 0.0f;
    // まわりを暗く沈めている強さ（0〜1。演出が頼む。なめらかに追う）。
    float hush = 0.0f;
    // 口と、命中した所の、最後に写せた UV。
    float mouthU = 0.5f;
    float mouthV = 0.6f;
    float hitU = 0.5f;
    float hitV = 0.5f;
    // 内の光（ひょうたんの画素を内から灯す強さ。なめらかに追う）と、ひょうたんの中心の、最後に写せた UV。
    float aura = 0.0f;
    float gourdU = 0.5f;
    float gourdV = 0.6f;
    // 火を吸った後の色と強さへの寄り（0〜1。なめらかに追う）。
    float fire = 0.0f;
};

// 撃った煙を場の霧へ戻す予約。近くに炎の域がある間は待ち、消えてから地面へ落とす。
struct GourdFogDeposit {
    bool active = false;
    HIKARI::GameProjectFloat3 ground{};
    // 落とし始めの高さ（地面から）。終点の煙は爆ぜた高さから地面へ降ろす。
    float dropHeight = 0.0f;
    float smokeLeft = 0.0f;
    float smokePerFrame = 0.0f;
    // この固定 tick の間に戻す速さ（煙／秒）。0 は待機中。描画側が読む。
    float rate = 0.0f;
    int delayFrames = 0;
    int age = 0;
};

// 炎の域（砲口・命中）が残っている場所。戻す煙はこの近くを避ける。
struct GourdFireZone {
    int framesLeft = 0;
    HIKARI::GameProjectFloat3 position{};
};

struct GourdShot : HIKARI::Component {
    HIKARI_COMPONENT(GourdShot, "ヒョウタン砲撃")

    FIELD(bool, enabled, true, "有効", HIKARI::Group("砲撃の時間と消費"))
    // 撃ってすぐ動けるように、構えと後隙は短く、構えと後隙の後半は歩ける。
    FIELD(int, windupFrames, 6, "構えの前隙 (F)", HIKARI::Range(0, 7200))
    // 単発が基本：重い 1 発を、構え → 発射 → 後隙で 1 発ずつ撃つ。押し続けても、後隙が明けてから構え直して次の 1 発
    // （rapidFire を入れると、前の、押し続けで速くなる連射になる）。
    FIELD(bool, rapidFire, false, "押し続けの連射（切で単発。押し続けても、後隙が明けてから構え直して 1 発ずつ）",
          HIKARI::Tip("切：下の連射の 4 項目は使いません。1 発ごとに、構え（windupFrames）と後隙（recoveryFrames）が"
                      "掛かります。"))
    // 長押し連射の最初の間隔。n 発目の後の間隔は
    // max(rapidMinFrames, round(repeatFrames / min(rapidMax, 1 + rapidAccel × (n − 1))))。
    FIELD(int, repeatFrames, 24, "長押し連射の最初の間隔 (F)", HIKARI::Range(1, 7200))
    static constexpr float rapidAccel = 0.5f; // 1 発ごとに連射が速くなる割合 (+倍)
    static constexpr float rapidMax = 3.0f;   // 連射の速さの上限 (倍)
    // 連射の間隔の下限 (F)
    // 既定は 24・16・12・10・8・8… F。攻撃を離すと次の長押しは最初の間隔に戻ります。
    static constexpr int rapidMinFrames = 4;
    FIELD(int, recoveryFrames, 20, "最後の発射からの後隙 (F)", HIKARI::Range(0, 7200))
    FIELD(int, rollCancelFrames, 6, "後隙をローリングで打ち切れる最初の F（発射から）", HIKARI::Range(0, 7200))
    FIELD(int, moveCancelFrames, 12, "後隙の間に歩き出せる最初の F（発射から）", HIKARI::Range(0, 7200))
    FIELD(float, shotMoveScale, 0.75f, "構えと後隙の後半の歩行倍率", HIKARI::Range(0.0f, 1.0f))
    // 後隙を吸い込みで取り消せる最初の F
    // 構えの間と、打ち切れる F より前の後隙に押したローリングは消えずに、打ち切れる F に出ます。押し続けている間は、
    // 後隙が明けても次の発射まで連射が続きます（ローリングでは打ち切れます）。
    static constexpr int absorbCancelFrames = 6;
    static constexpr int inputBufferFrames = 12; // 先行入力 (F)
    FIELD(float, staminaCost, 25.0f, "一発のスタミナ消費（0 は制限なし）", HIKARI::Range(0.0f, 100000.0f))
    FIELD(float, smokeCost, 20.0f, "一発の煙消費（0 は制限なし）", HIKARI::Range(0.0f, 100000.0f))
    FIELD(float, recoilDistance, 0.7f, "プレイヤー反動距離 (m)", HIKARI::Range(0.0f, 100.0f))
    FIELD(int, recoilFrames, 8, "プレイヤー反動時間 (F)", HIKARI::Range(1, 600))
    static constexpr float recoilEasePower = 2.0f;  // 反動の出だしの速さ（1 は等速、2 は初め速くあとゆっくり）
    static constexpr float aimTurnSpeed = 573.0f;   // 構えの間に撃つ向きへ振り向く速さ (度/s)
    static constexpr float aimMinVertical = -0.05f; // ロックなしで撃つ向きの下向きの限界（方向の y）
    FIELD(float, aimAssistDegrees, 35.0f, "ロックなしの照準補助：カメラ正面から左右の角度 (度、0 は無効)",
          HIKARI::Range(0.0f, 90.0f))
    FIELD(float, aimAssistRange, 25.0f, "ロックなしの照準補助：届く距離 (m)", HIKARI::Range(0.0f, 200.0f),
          HIKARI::Tip("ロックオン中は対象へ撃ちます。ロックしていない時は、照準補助の範囲にロックできる相手がいれば"
                      "いちばん正面に近い相手へ、いなければカメラの正面へ撃ちます。"))
    static constexpr float gourdRecoilDistance = 0.62f; // ヒョウタン反動距離 (m)
    static constexpr int gourdRecoilFrames = 8;         // ヒョウタン反動時間 (F)
    static constexpr float gourdWindupPull = 0.22f;     // 構え中にヒョウタンを引く距離 (m、0 は無効)
    // 発射の手応え（カメラ）。押し続けの連射の 2 発目からは弱める（画面が震え続けない）。振動と、火弾の倍率は
    // GourdFeedback の値。
    static constexpr float feelKickDistance = 0.16f;   // 発射でカメラが後ろへ押される幅 (m、0 は無効)
    static constexpr float feelFovDegrees = 1.4f;      // 発射で広がる視野角 (度、0 は無効)
    static constexpr float feelShakeAmplitude = 0.03f; // 発射のカメラの揺れ幅 (m、0 は無効)
    static constexpr int feelCameraFrames = 10;        // …カメラが戻るまで (F)
    // 押し続けの連射の 2 発目からの割合 (0〜1)
    // 1 発目（押して最初の 1 発）は上の値のまま、押し続けて出る 2 発目からは、この割合に弱めます。火弾は、
    // 後退と視野角が 1.6 倍になります。
    static constexpr float feelChainScale = 0.5f;
    // 押して最初の 1 発：命中の止め (F。相手の止めより長い時だけ効く)
    // 押して最初の 1 発が当たった時だけ、止めを長く・カメラの押しを強くします（単発なら毎回）。連射（rapidFire）の 2
    // 発目からは、相手の Damageable の値のまま（連射で画面が止まり続けない）。
    static constexpr int leadHitStopFrames = 6;
    static constexpr float leadHitCameraScale = 1.6f; // …命中のカメラの押しと視野角の広がりの倍率
    FIELD(float, damage, 40.0f, "基礎威力", HIKARI::Range(0.0f, 100000.0f), HIKARI::Group("弾の数値"))
    FIELD(float, fireShotDamageScale, 2.0f, "火弾の威力の倍率（火弾の状態の間に撃った弾）", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, initialSpeed, 60.0f, "初速 (m/s)", HIKARI::Range(0.1f, 1000.0f))
    FIELD(float, range, 15.0f, "霧散する距離 (m)", HIKARI::Range(0.1f, 1000.0f))
    FIELD(float, falloffStart, 10.0f, "威力・大きさ・濃さの減衰開始 (m)", HIKARI::Range(0.0f, 1000.0f))
    FIELD(float, finalDamageRatio, 0.2f, "射程端の威力倍率", HIKARI::Range(0.0f, 1.0f))
    static constexpr float finalSpeedRatio = 0.25f;   // 射程端の弾速倍率
    static constexpr float projectileRadius = 0.18f;  // 弾の当たり半径 (m)
    static constexpr float finalRadiusScale = 3.0f;   // 射程端の大きさ倍率
    static constexpr float finalDensityRatio = 0.15f; // 射程端の煙の濃さ倍率
    FIELD(HIKARI::VfxAsset, shellEffect, (HIKARI::VfxAsset{"80ac20536e6b4989b654e6ba7b223c24"}),
          "飛んでいる火の弾（燃える流体の域）", HIKARI::Group("炎の弾・砲口・命中のエフェクト"))
    static constexpr float shellScale = 1.5f;  // 火の弾の源の大きさ倍率（0 は無効）
    static constexpr int shellFlashFrames = 3; // 命中の瞬間に弾の域が熱い閃きを弾く時間 (F)
    static constexpr int shellFadeFrames = 8;  // 命中・霧散の後に弾の域を消すまでの時間 (F)
    FIELD(HIKARI::VfxAsset, muzzleEffect, (HIKARI::VfxAsset{"a464fd20f18f7a9f5426b1050bb22283"}),
          "砲口の発射エフェクト（火の輪）")
    static constexpr float muzzleScale = 1.7f; // 砲口のエフェクトの源の大きさ倍率（0 は無効）
    FIELD(HIKARI::VfxAsset, impactEffect, (HIKARI::VfxAsset{"45c172ae00b625b1e245690a8a313e3d"}),
          "命中の爆発エフェクト")
    static constexpr float impactScale = 1.6f;    // 命中の爆発の源の大きさ倍率（0 は無効）
    static constexpr float impactFarScale = 0.6f; // 射程端で命中した時の爆発の倍率
    // 爆発を出す位置を命中点から撃った側へ戻す距離 (m)
    // 流体の域は同時に 6 個までしか描けません。連射中は、砲撃の炎の域（砲口の炎 1・命中の爆発 2・弾）が合わせて 4
    // 個を目安に、冷却中の弾などを止めます（場の霧が消えないようにするため。ボスの斬撃などが域を使う間は、
    // その分だけ減ります）。弾と砲口の資産は +X が前、爆発は世界の向き。倍率は源（噴き出し口）だけに効き、
    // 流体の域の大きさは資産の値です。炎の色・明るさ・消える速さ・画面の波紋は各資産で調整します。
    // 爆発を敵の体に重ねて出すと隠れて小さく暗く見えるので、少し手前で出します。霧散（射程切れ）では爆発を出しません。
    static constexpr float impactStandoff = 0.6f;
    // 火弾（GourdProjectile.fire）は、ふだんの弾と同じ枠・同じ入力の別の資産で出す（流体域の数は増やさない）。
    // 資産を空にすると、その部分はふだんの弾の資産と倍率で出る。
    FIELD(HIKARI::VfxAsset, fireShellEffect, (HIKARI::VfxAsset{"7e5d6bba578986bc1203bc0bac526420"}),
          "火弾：飛んでいる弾（空ならふだんの弾の資産）", HIKARI::Group("火弾のエフェクトと手応え"))
    static constexpr float fireShellScale = 1.5f; // 火弾：弾の源の大きさ倍率（0 は無効）
    FIELD(HIKARI::VfxAsset, fireMuzzleEffect, (HIKARI::VfxAsset{"342315cc01503eae1bc77ccdd5b16e50"}),
          "火弾：砲口の発射エフェクト（空ならふだんの資産）")
    static constexpr float fireMuzzleScale = 1.7f; // 火弾：砲口のエフェクトの源の大きさ倍率（0 は無効）
    FIELD(HIKARI::VfxAsset, fireImpactEffect, (HIKARI::VfxAsset{"e3d2200c3c34e9fea2dfc0d23118a048"}),
          "火弾：命中の爆発エフェクト（空ならふだんの資産）")
    static constexpr float fireImpactScale = 1.8f; // 火弾：命中の爆発の源の大きさ倍率（0 は無効）
    // 火弾の状態が始まった瞬間に、ヒョウタンの口から短く炎を噴く合図（1 回だけ。延長では出さない）。
    FIELD(HIKARI::VfxAsset, fireStartEffect, (HIKARI::VfxAsset{"58ea134da39dbbe24b7379ba0159bf66"}),
          "火弾の状態が始まった合図（ヒョウタンの口から短く噴く炎。空なら出さない）")
    static constexpr float fireStartScale = 1.0f;       // …合図の源の大きさ倍率（0 は無効）
    static constexpr float fireGourdRecoilScale = 1.4f; // 火弾の発射：ヒョウタンが跳ねる距離の倍率
    // 命中の手応えの倍率は、カメラの押しと視野角の広がりだけに掛ける（揺れ幅には掛けない。連射で震え続けない）。
    static constexpr float fireHitCameraScale = 2.2f; // 火弾の命中：カメラの押しと視野角の広がりの倍率
    // 火弾の命中の止め (F。相手の止めより長い時だけ効く)
    // 火弾（火を吸った後の弾）は、ふだんの弾と同じ枠で、火弾用の資産に替えて出します（流体の域の数は増えません）。
    // 色・明るさ・太さ・消える速さは各資産で調整します。始まりの合図は、火弾の状態が始まった時に 1
    // 回だけ出ます（吸い続けて残りを延ばした時は出ません）。火弾の発射のカメラ・振動の倍率は、項目ではなく
    // GourdFeedback の値です。命中の倍率は、相手の Damageable の命中のカメラの値に掛けます（揺れ幅には掛けません）。
    static constexpr int fireHitStopFrames = 9;
    // 最終段階（第 3 段階の島の上の戦い）の間だけ、規則の側が「目覚めた」にする（GourdShotRules::SetAwakened）。
    // 資産の項目は、既定を空にして場面で入れる。
    FIELD(bool, awakenEnabled, true, "目覚めた砲撃を使う（切ると、最終段階でもふだんの砲撃のまま）",
          HIKARI::Group("最終段階：目覚めたひょうたんの砲撃"),
          HIKARI::Tip("第 3 段階の島の上の戦いの間だけ、砲撃が変わります：溜めが長く、煙を多く使い、弾は遠くまで同じ速さで"
                      "飛びます。撃った時に狙った所（ロックの対象。ロックしていなければ、ロックできる相手のうち正面にいちばん"
                      "近い相手）へまっすぐ飛び、相手は追いません（動く相手には外れることがあります）。威力は距離で減りません。"
                      "火を吸った後（火弾の状態）は、炎の色の資産（awakenFire…）に替わり、手応えも強まります。"
                      "飛んでいる弾は粒子の火の玉（速い弾に流体の域は付いて"
                      "来られない）、砲口と命中は流体の炎と黒煙の資産に、粒子の炎と煙を重ねます。"
                      "流体の資産は、域を大きく作ってあるので、倍率は 1 のまま使います（倍率は源だけに効きます）。"
                      "色は、ふだんの弾と同じ青緑の炎です（ボスの橙の火と見分ける）。ひょうたんの変化（目覚め・溜め・発射）は、"
                      "粒子ではなく全画面の効果（awakenFxProfile：ひょうたんが内から灯る光・口への寄り・陽炎・屈折の輪・閃き・"
                      "放射状の流れ）で見せます。"))
    FIELD(int, awakenWindupFrames, 42, "…構えの前隙 (F。溜めの長さ)", HIKARI::Range(0, 7200))
    FIELD(float, awakenSmokeCost, 45.0f, "…一発の煙消費（0 は制限なし）", HIKARI::Range(0.0f, 100000.0f))
    FIELD(float, awakenDamageScale, 1.0f, "…威力の倍率（基礎威力に掛ける。距離で減らない）", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, awakenSpeed, 58.0f, "…弾の速さ (m/s。60 を超えると、弾に付いて動く流体の域が付いて来られない)",
          HIKARI::Range(1.0f, 1000.0f))
    FIELD(float, awakenRange, 260.0f, "…届く距離 (m)", HIKARI::Range(1.0f, 2000.0f))
    FIELD(float, awakenRadius, 0.9f, "…弾の当たり半径 (m)", HIKARI::Range(0.01f, 10.0f))
    FIELD(float, awakenHomingDegrees, 0.0f,
          "…的を追って曲がる速さ (度/秒。0 で追わない：撃った時に狙った所へまっすぐ飛び、動く相手には外れることがある)",
          HIKARI::Range(0.0f, 2000.0f))
    FIELD(float, awakenLoft, 0.14f,
          "…的を追う時だけ、撃ち出す向きを上へ起こす量（向きの y へ足す。弾は山なりに出て、的へ曲がって行く）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, awakenRecoilDistance, 2.2f, "…プレイヤー反動距離 (m)", HIKARI::Range(0.0f, 100.0f))
    FIELD(int, awakenRecoilFrames, 14, "…プレイヤー反動時間 (F)", HIKARI::Range(1, 600))
    FIELD(float, awakenFeelScale, 2.4f, "…発射のカメラの押しと視野角の広がりの倍率", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, awakenShakeScale, 3.0f, "…発射のカメラの揺れ幅の倍率", HIKARI::Range(0.0f, 10.0f))
    FIELD(int, awakenFeelFrames, 18, "…発射のカメラが戻るまで (F)", HIKARI::Range(1, 120))
    FIELD(float, awakenBlurStrength, 0.55f, "…発射の瞬間の放射状のぼかしの強さ（0 で出さない。awakenBlurProfile が要る）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, awakenBlurSeconds, 0.22f, "…ぼかしが消えるまでの秒", HIKARI::Range(0.02f, 2.0f))
    FIELD(HIKARI::PostProfile, awakenBlurProfile, {}, "…放射状のぼかしのポストエフェクトの設定（筋斗雲の速さの効果と同じ物）")
    FIELD(int, awakenHitStopFrames, 13, "…命中の止め (F。相手の止めより長い時だけ効く)", HIKARI::Range(0, 60))
    FIELD(float, awakenHitCameraScale, 3.4f, "…命中のカメラの押しと視野角の広がりの倍率", HIKARI::Range(0.0f, 10.0f))
    FIELD(HIKARI::PostProfile, awakenFxProfile, {},
          "…全画面の効果（GourdAwaken のプロファイル。空なら出さない。効果の形は、効果の資産の項目で調整する）")
    FIELD(float, awakenFxHaze, 0.45f, "…目覚めている間、ひょうたんのまわりに立つ陽炎の強さ（0 で出さない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, awakenFxChargePull, 1.7f, "…溜めの間、画が口へ寄る強さ（溜め切った時）", HIKARI::Range(0.0f, 4.0f))
    FIELD(float, awakenFxChargeHaze, 1.2f, "…溜めの間に足す陽炎（溜め切った時）", HIKARI::Range(0.0f, 4.0f))
    FIELD(float, awakenFxChargeGlow, 0.9f,
          "…溜めの間、口のまわりの画が青緑に明るむ強さ（溜め切った時。閃きと同じ掛け算。0 で出さない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, awakenFxGatherRing, 0.8f, "…溜めの間、外から口へすぼまる屈折の輪の強さ（0 で出さない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, awakenFxGatherRingSeconds, 0.24f, "…すぼまる輪 1 つの秒", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, awakenFxFirePulse, 1.0f, "…撃った瞬間の、口から広がる輪・閃き・流れの強さ（0 で出さない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, awakenFxPulseSeconds, 0.42f, "…その一拍の秒", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, awakenFxPulseRadius, 1.25f, "…輪が広がり切る半径（画面の高さを 1）", HIKARI::Range(0.1f, 3.0f))
    FIELD(float, awakenFxFlash, 0.5f, "…閃きの強さ（一拍 1 で）", HIKARI::Range(0.0f, 4.0f))
    FIELD(float, awakenFxFlow, 0.7f, "…放射状の流れの強さ（一拍 1 で）", HIKARI::Range(0.0f, 1.0f))
    FIELD(
        float, awakenFxHitFrame, 1.0f,
        "…頭に当てた瞬間の一枚：画を明暗 2 つに割る強さ（止めと重なって、静止画のように打撃を刻む。胴への命中では出さない。"
        "0 で出さない）",
        HIKARI::Range(0.0f, 1.0f))
    FIELD(int, awakenFxHitFrameFrames, 3, "…その一枚を見せる長さ (F)", HIKARI::Range(0, 30))
    FIELD(float, awakenFxHitFlow, 1.0f, "…命中した所から外へ、画が弾ける強さ（放射状のぼかし。0 で出さない）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, awakenFxHitZoom, 0.09f, "…命中した所へ、画が一瞬寄る割合（0 で寄らない）", HIKARI::Range(0.0f, 0.4f))
    FIELD(float, awakenFxHitChroma, 22.0f, "…命中の色ずれ（1080p の画素。0 で出さない）", HIKARI::Range(0.0f, 48.0f))
    FIELD(float, awakenFxHitSeconds, 0.45f, "…弾け・寄り・色ずれが引くまでの秒", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, awakenFxHitBodyShare, 0.6f, "…胴への命中の時の、弾け・寄り・色ずれの割合（頭が 1）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, awakenFxImpactRing, 1.4f, "…命中した所から広がる屈折の輪の強さ（0 で出さない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, awakenFxImpactMeters, 22.0f, "…その輪が広がり切る半径 (m。画面の上の大きさは距離で変わる)",
          HIKARI::Range(1.0f, 200.0f))
    FIELD(float, awakenFxImpactSeconds, 0.5f, "…その輪の秒", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, awakenFxHitFlash, 0.6f,
          "…命中の瞬間、当たった所のまわりの画が明るむ強さ（胴への命中。閃きと同じ掛け算。0 で出さない）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, awakenFxHitFlashHead, 1.3f, "…頭への命中の時の、その強さ",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, awakenFxHitFlashSeconds, 0.22f, "…その明るみが引くまでの秒", HIKARI::Range(0.02f, 2.0f))
    FIELD(float, awakenFxHitPunch, 0.85f,
          "…命中の瞬間、当たった所から離れた画を暗く沈める強さ（爆発が浮いて、重く見える。0 で出さない）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, awakenFxHitPunchSeconds, 0.5f, "…その沈みが戻るまでの秒", HIKARI::Range(0.02f, 2.0f))
    FIELD(float, awakenFxAura, 0.4f,
          "…目覚めている間、ひょうたんが内から灯る強さ（ひょうたんの画素だけを青緑に明るくする。0 で出さない）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, awakenFxAuraCharge, 1.0f, "…溜めの間に足す内の光（溜め切った時）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, awakenFxAuraPulse, 0.9f, "…撃った瞬間・目覚めた瞬間に足す内の光（一拍 1 で。引いて行く）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, awakenFxAuraShow, 0.5f, "…演出が吸い込ませている間の内の光（吸い込み 1 で）", HIKARI::Range(0.0f, 8.0f))
    FIELD(bool, awakenIgniteBurst, true, "…目覚めた瞬間（目覚めのカット）に、口から砲口の炎を噴く")
    FIELD(HIKARI::Color3, awakenFxAuraColor, (HIKARI::Color3{0.2f, 0.95f, 1.0f}),
          "…ひょうたんの内の光の色（ふだん。表示の色）")
    FIELD(HIKARI::Color3, awakenFxFlashColor, (HIKARI::Color3{0.55f, 0.95f, 1.0f}), "…閃きの色（ふだん）")
    FIELD(HIKARI::VfxAsset, awakenFireChargeEffect, {}, "火を吸った後の目覚めた砲撃：溜めの炎（空なら、ふだんの溜めの資産）",
          HIKARI::Group("最終段階：火を吸った後の目覚めた砲撃"),
          HIKARI::Tip("火弾の状態（火を吸った後の数秒）の間の目覚めた砲撃は、炎の色の資産に替わり、全画面の効果の色も炎の色へ"
                      "寄り、手応え（内の光・輪・閃き・揺れ・大蛇のひるみ）が強まります。威力には、火弾の倍率が掛かります。"))
    FIELD(HIKARI::VfxAsset, awakenFireMuzzleEffect, {}, "…砲口の炎と黒煙（空なら、ふだんの目覚めた砲口の資産）")
    FIELD(HIKARI::VfxAsset, awakenFireCometEffect, {}, "…飛んでいる弾（空なら、ふだんの目覚めた弾の資産）")
    FIELD(HIKARI::VfxAsset, awakenFireImpactEffect, {}, "…命中の爆発（空なら、ふだんの目覚めた命中の資産）")
    FIELD(HIKARI::VfxAsset, awakenFireImpactBlastEffect, {}, "…命中の煙の柱と押しの波（空なら、ふだんの資産）")
    FIELD(float, awakenFireImpactBlastScale, 2.0f, "…その大きさの倍率", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, awakenFireFxScale, 1.3f, "…全画面の効果（内の光・陽炎・閃き・押し）の倍率（屈折の輪には掛けない）",
          HIKARI::Range(1.0f, 4.0f))
    FIELD(float, awakenFireFeelScale, 1.35f, "…発射のカメラの押しと揺れの倍率（目覚めた砲撃の値に掛ける）",
          HIKARI::Range(1.0f, 4.0f))
    FIELD(HIKARI::Color3, awakenFireAuraColor, (HIKARI::Color3{1.0f, 0.4f, 0.06f}), "…ひょうたんの内の光の色（表示の色）")
    FIELD(HIKARI::Color3, awakenFireFlashColor, (HIKARI::Color3{1.0f, 0.62f, 0.3f}), "…閃きの色")
    FIELD(HIKARI::VfxAsset, awakenChargeEffect, {},
          "…溜めの間、ひょうたんの口へ流れ込む光る霧の筋（流体。+X が口の向く先。入力 on。空なら出さない）")
    FIELD(float, awakenChargeScale, 1.0f, "…その大きさの倍率", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, awakenChargePull, 220.0f,
          "…溜めの間、足元の霧をひょうたんの口へ引き寄せる加速度 (m/s2。0 で引かない。撃つと、砲口の押しで吹き飛ぶ)",
          HIKARI::Range(0.0f, 2000.0f))
    FIELD(float, awakenChargePullRadius, 4.5f, "…引き寄せる力を並べる輪の半径 (m)", HIKARI::Range(0.5f, 20.0f))
    FIELD(HIKARI::VfxAsset, awakenCometEffect, {},
          "…飛んでいる弾（粒子の火の玉と尾。入力 fly・flash を持つ資産。空なら火弾の域）")
    FIELD(float, awakenCometScale, 1.0f, "…その大きさの倍率", HIKARI::Range(0.0f, 8.0f))
    FIELD(int, awakenCometFadeFrames, 60, "…当たった後、尾の煙が消えるまで資産を残す時間 (F)", HIKARI::Range(0, 600))
    FIELD(HIKARI::VfxAsset, awakenMuzzleEffect, {}, "…砲口の炎と黒煙（流体。+X が前。空なら火弾の砲口の資産）")
    FIELD(float, awakenMuzzleScale, 1.0f, "…その源の大きさ倍率", HIKARI::Range(0.0f, 8.0f))
    FIELD(HIKARI::VfxAsset, awakenMuzzleBlastEffect, {}, "…砲口の炎と煙の連番（粒子。空なら出さない）")
    FIELD(float, awakenMuzzleBlastScale, 0.6f, "…その大きさの倍率", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, awakenMuzzleFogScale, 3.0f, "…砲口で足元の霧を押し広げる半径と速さの倍率", HIKARI::Range(0.0f, 10.0f))
    FIELD(HIKARI::VfxAsset, awakenImpactEffect, {},
          "…命中の爆発（流体の炎と黒煙。大蛇への命中では出さない。空なら火弾の命中の資産）")
    FIELD(float, awakenImpactScale, 1.0f, "…その源の大きさ倍率", HIKARI::Range(0.0f, 8.0f))
    FIELD(HIKARI::VfxAsset, awakenImpactBlastEffect, {}, "…命中の大きな爆発（粒子：炎・爆炎・煙の柱・火の粉。空なら出さない）")
    FIELD(float, awakenImpactBlastScale, 1.6f, "…その大きさの倍率（大きいと煙が画面を覆って、当たった所が見えない）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, awakenImpactStandoff, 6.5f, "…爆発を出す位置を命中点から撃った側へ戻す距離 (m)", HIKARI::Range(0.0f, 10.0f))
    FIELD(
        bool, awakenImpactOnTarget, false,
        "…大蛇への命中でも、流体の爆発を出す（入れると、近くで当てた時に青白い煙が画面を 1 秒ほど覆い、当たった手応えの"
        "止め・輪・閃きが見えない。ふだんは切り、命中は全画面の効果・止め・カメラ・振動で見せる）")
    FIELD(float, awakenChargeLingerSeconds, 0.05f,
          "…溜めが終わった後、溜めの炎の域を残す秒（撃った時は、砲口の炎を出す時にすぐ止める）", HIKARI::Range(0.0f, 3.0f))
    static constexpr float muzzleRadius = 0.65f;      // 砲口の押し広げ半径 (m)
    static constexpr float muzzleStrength = 14.0f;    // 砲口の押し広げ速度 (m/s)
    static constexpr float impactRadius = 3.2f;       // 命中・霧散で足元の霧を押し広げる半径 (m)
    static constexpr float impactStrength = 24.0f;    // 命中・霧散で足元の霧を押し広げる速度 (m/s)
    static constexpr float impactGroundReach = 5.0f;  // 足元の霧に届く高さ (m。これより高い所で爆ぜると霧は動かない)
    static constexpr float impactGroundOffset = 0.3f; // 霧を押す中心の地面からの高さ (m)
    static constexpr float shellWakeStrength = 22.0f; // 飛んでいる弾が足元の霧を左右へ割る加速度 (m/s2、0 は無効)
    static constexpr float shellWakeRadius = 0.8f;    // 弾が霧を割る力の半径 (m)
    // 弾道の左右へ力を置く幅 (m)
    // 霧を押す力は、重なっている流体の域すべてに効きます。爆発の炎の域を吹き飛ばさないように、
    // 爆ぜた点の真下の地面で押します（高い所ほど弱い）。
    static constexpr float shellWakeSpread = 0.5f;
    // 1 発の戻りは 1 発の消費（smokeCost）より少なくする。多いと、場の霧が無くても足元へ撃って吸い直すだけで
    // 煙が増える。
    FIELD(float, fogReturnSmoke, 8.0f, "1 発が場の霧へ戻す煙の量（0 は戻さない）", HIKARI::Range(0.0f, 1000.0f),
          HIKARI::Group("撃った煙を場の霧へ戻す"),
          HIKARI::Tip("吸って撃った煙は、弾の終点（命中・射程切れ）の地面へ冷たい煙として戻り、また吸えます。"
                      "戻す量は一発の煙消費とは別の値です（消費を 0 にして試し撃ちしても戻ります）。"
                      "戻す量は一発の消費より少なくしておきます（多いと、"
                      "場の霧が無くても足元へ撃って吸い直すだけで煙が増えます）。"
                      "場の霧へ入れる煙は重なっている炎の域にも入るので、炎が消えるまで待ってから落とします。"
                      "同じ場所へ撃ち続けると、撃ち終えた後にまとめて湧きます。"
                      "地面に届かない高さで終わった弾の煙は戻りません。"
                      "流体への提出は、砲撃の全部で 1 描画フレームに 24 個までです。"))
    static constexpr float fogReturnRadius = 1.4f;    // 落とす煙の半径 (m)
    static constexpr float fogReturnHeight = 0.35f;   // 落とす煙の中心の地面からの高さ (m)
    static constexpr int fogReturnFrames = 40;        // 1 か所の煙を出し切る時間 (F)
    static constexpr int fogReturnDelayFrames = 6;    // 弾が終わってから落とし始めるまで (F)
    static constexpr int fogReturnFallFrames = 14;    // 終点の煙が爆ぜた高さから地面へ降りる時間 (F、0 は最初から地面)
    static constexpr float fogReturnSink = 1.5f;      // 落とす煙を下へ押す速さ (m/s)
    static constexpr float fogReturnWander = 0.5f;    // 落とす中心を回す半径 (m、0 は丸い塊のまま)
    static constexpr float fogReturnSwirl = 1.2f;     // 落とす煙を横へ流す速さ (m/s、渦を巻いて広がる)
    static constexpr float fogReturnClearance = 3.4f; // 炎の域からこの距離 (m) 以内には落とさず、炎が消えるまで待つ
    static constexpr int impactFireFrames = 48;       // 命中の爆発の域が残る時間 (F、資産の長さに合わせる)
    static constexpr int muzzleFireFrames = 18;       // 砲口の炎の域が残る時間 (F、資産の長さに合わせる)
    FIELD(int, traceEveryFrames, 0, "弾道ログ間隔（0 はログ無効）", HIKARI::Range(0, 7200), HIKARI::Group("検証"))

    GourdFeedback feedback{};
    GourdShotPhase phase = GourdShotPhase::Idle;
    bool attackHeld = false;
    bool attackPressed = false;
    int attackBuffer = 0;
    uint64_t processedTick = 0;
    uint64_t beginTick = 0;
    uint64_t nextFireTick = 0;
    uint64_t recoveryEndTick = 0;
    uint64_t lastShotTick = 0;
    uint64_t shotsFired = 0;
    // 最後に撃った弾が火弾だったか（発射の手応えを強めるかを、手応えの側が読む）。
    bool lastShotFire = false;
    // 最終段階の目覚めた砲撃の間か（第 3 段階の規則が毎 tick 入れる）と、最後に撃った弾が目覚めた弾だったか。
    bool awakened = false;
    bool lastShotAwakened = false;
    // 第 3 段階の間か（第 3 段階の規則が毎 tick 入れる）。その間は、撃っても場の霧を動かさない：砲口・目覚めた溜め・
    // 飛んでいる弾の下・命中で足元の霧を押す力と、終点で霧を戻す注入を出さない。
    bool fogStill = false;
    // 演出（ひょうたんの目覚めのカット）が頼む、口へ吸い込む強さ（頼まれたフレームだけ効く。0 は無し）。霧の筋の側と、
    // 全画面の効果の側が、それぞれ読んで消す。
    float showGather = 0.0f;
    float showPull = 0.0f;
    float showHush = 0.0f;
    // 溜めが終わってから、口の霧の筋の域を残している秒（負は、出していない）と、いま出しているのが炎の色の資産か。
    float chargeLinger = -1.0f;
    bool chargeFire = false;
    // 目覚めた合図（目覚めのカットで口が開いた）と、目覚めた弾の命中：出すたびに増える番号と、当たった所。
    uint32_t awakenIgniteSerial = 0;
    uint32_t awakenImpactSerial = 0;
    // 目覚めた瞬間の、口の炎の予約（表現の側が出して消す）。
    bool igniteBurstPending = false;
    HIKARI::GameProjectFloat3 awakenImpactAt{};
    // その命中が、的の頭への命中だったか。
    bool awakenImpactHead = false;
    GourdAwakenFxState awakenFx{};
    // 溜めの間、口へ集まるエフェクトと、粒子の爆風（砲口・命中）の再生。
    HIKARI::GameProjectVfxPlaybackHandle chargeVfx{};
    std::array<HIKARI::GameProjectVfxPlaybackHandle, 3> blastLive{};
    uint32_t blastCursor = 0;
    // 押し続けている間の何発目か。離すと 0 に戻り、次の長押しは最初の間隔から。
    int chainShots = 0;
    bool chainHeld = false;
    uint64_t dryFires = 0;
    uint64_t nextProjectileId = 1;
    // 撃てない理由。変わった時だけログに出す。
    GourdShotBlock blockedReason = GourdShotBlock::None;
    bool muzzlePending = false;
    HIKARI::GameProjectFloat3 muzzlePosition{};
    HIKARI::GameProjectFloat3 muzzleDirection{0.0f, 0.0f, 1.0f};
    // 構えの間と押し続けている間の狙い（ヒョウタンの位置と撃つ向き）。ボスが「撃とうとしている」を読む。
    HIKARI::GameProjectFloat3 aimOrigin{};
    HIKARI::GameProjectFloat3 aimDirection{0.0f, 0.0f, 1.0f};
    bool vfxAccepted = true;
    bool fluidAccepted = true;
    // 他の表現（ボスの斬撃）が使う流体域の数。使う側が毎フレーム入れ、砲撃の枠をその分だけ減らす。
    size_t reservedDomains = 0;
    uint32_t fluidSubmissions = 0;
    uint32_t droppedVisuals = 0;
    uint32_t groundPushCursor = 0;
    uint32_t burstCursor = 0;
    uint64_t burstsPlayed = 0;
    uint32_t fireZoneCursor = 0;
    float fogReturned = 0.0f;
    float fogReturnQueued = 0.0f;
    std::array<GourdProjectile, kGourdProjectileCapacity> projectiles{};
    std::array<GourdGroundPush, kGourdGroundPushCapacity> groundPushes{};
    std::array<GourdShotBurst, kGourdBurstCapacity> bursts{};
    std::array<GourdFogDeposit, kGourdFogDepositCapacity> fogDeposits{};
    std::array<HIKARI::GameProjectVfxPlaybackHandle, kGourdMuzzleLiveCapacity> muzzleLive{};
    std::array<HIKARI::GameProjectVfxPlaybackHandle, kGourdImpactLiveCapacity> impactLive{};
    uint32_t muzzleLiveCursor = 0;
    uint32_t impactLiveCursor = 0;
    std::array<GourdFireZone, kGourdFireZoneCapacity> fireZones{};
};

} // namespace Project_TD2_2
