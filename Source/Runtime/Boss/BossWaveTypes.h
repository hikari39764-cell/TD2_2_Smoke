#pragma once

#include <cstddef>
#include <cstdint>

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2 {

// 同時に飛ぶ斬撃・ナイフの枠。連撃 5 撃とナイフ 3 本が重なっても足りる数。
inline constexpr size_t kBossWaveCapacity = 12;
// 当たった所の爆発の枠。
inline constexpr size_t kBossBlastCapacity = 6;
// 斬撃が消えた所などに置く残り煙の枠（爆発の跡の煙も、炎が消えるまで待つ間ここに入る）。
// 出している枠は 1 つが場の霧の域の干渉を 1 つ使う（BossSmoke の kEmitBudget の中）。
inline constexpr size_t kBossDepositCapacity = 20;

// 飛んでいる霞の斬撃（三日月）か投げナイフか、回し蹴りの霞の輪。当たり判定は煙と別に持つので、場の霧を吸われても
// 斬撃は消えない（吸い込みの扇に入った斬撃・ナイフは、それ自体が吸われて消える）。
struct BossWave {
    bool active = false;
    bool knife = false;
    // 回し蹴りの霞の輪：position を中心（地面）に、radius から maxRadius まで speed で広がる。
    bool ring = false;
    // 炎爆の小さい火球の着弾の輪：見た目は、流体を持たない軽い輪を輪ごとに出す（BossVisuals の UpdateRainRings）。
    bool lite = false;
    float radius = 0.0f;
    float maxRadius = 0.0f;
    // 足元の霧を最後に押した半径（押す 1 点の半径ぶん広がるごとに 1 回押す。負はまだ押していない）。
    float pushedRadius = -1.0f;
    // 当たった・無敵で抜けられた後は、もう当たらない（煙は飛び続ける）。
    bool done = false;
    // プレイヤーに当たった（エフェクトが刃を砕けさせる）。
    bool struck = false;
    // 吸い込みに捕まった：もう当たらず、火も残り煙も置かず、ヒョウタンの口へ引き込まれる。入りきった tick に、煙と
    // 吸い取りの知らせを渡して消える（途中で吸い込みをやめても最後まで進む）。
    bool captured = false;
    // 吸い込みの扇に入ったが、ヒョウタンが満杯で吸えなかった（記録を 1 回だけ出す。規則は読まない）。
    bool refused = false;
    // 捕まってからの tick と、入りきるまでの tick（同時に捕まえた分は、数 F ずつ遅らせて順に入れる）。
    int pullFrame = 0;
    int pullFrames = 0;
    // 捕まった時の位置・飛ぶ向き・幅の向き・幅。巻き込む向き（+1／−1）と、口へ向ける端（幅の向きの +1／−1 の側）。
    HIKARI::GameProjectFloat3 pullFrom{};
    HIKARI::GameProjectFloat3 pullDirection{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 pullAcross{1.0f, 0.0f, 0.0f};
    float pullWidth = 0.0f;
    float pullSide = 1.0f;
    float pullTip = 1.0f;
    // tick の始めの位置（引き込みの間、描画のフレームは前の tick との間を補間して置く）。
    HIKARI::GameProjectFloat3 previousPosition{};
    bool blow = false;
    int move = -1;
    int strike = 0;
    uint64_t id = 0;
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 direction{0.0f, 0.0f, 1.0f};
    // 三日月の幅の向き（飛ぶ向きに直交）。
    HIKARI::GameProjectFloat3 across{1.0f, 0.0f, 0.0f};
    float width = 0.0f;
    float fullWidth = 0.0f;
    float grow = 1.0f;
    float growStart = 1.0f;
    float thickness = 0.5f;
    float speed = 0.0f;
    float travelled = 0.0f;
    int damage = 0;
    // この tick に場の霧へ入れる煙の量（描画フレームで注入する。煙の単位）。
    float smokeRate = 0.0f;
    // 放った直後は斬撃のエフェクトの域と重なるので入れず、ここに貯めて後から足す。
    float smokeOwed = 0.0f;
    // 吸い込みで吸ったときにヒョウタンへ入る煙（Boss の waveAbsorbSmoke・knifeAbsorbSmoke）。
    float absorbSmoke = 0.0f;
    // 地面に残す火（幅 0 は塗らない）。斬撃は、この一撃に「線」が付く時に、放ってから消えるまで、飛んだ地面へ進む向きに
    // 直交する短い横線を Boss.burnLineStep m ごとに重ねて塗る（長さは火の幅 × burnLineLength の倍）。
    // 回し蹴りの輪は、この一撃に「輪」が付く時に、広がりきった所へ帯を 1 回塗る。
    float burnWidth = 0.0f;
    float burnSeconds = 0.0f;
    // 次の横線を塗る所（放った所から飛んだ m）と、塗った横線の数（横線ごとの乱数の番号）。火は刃の後ろ burnLineLag m
    // まで塗り、消える時に残りを塗る。
    float burnNext = 0.0f;
    uint32_t burnBars = 0;
    // 次の残り煙の横線を置く所（放った所から飛んだ m）と、置いた横線の数（横線ごとの乱数の番号）。
    float residueNext = 0.0f;
    uint32_t residueBars = 0;
    // この一撃に「交差」が付く時：斬撃が狙った所へ届いて爆ぜた時に塗る（放った時には塗らない）。
    // 吸われた斬撃は塗らない。
    bool crossPending = false;
    HIKARI::GameProjectFloat3 crossCenter{};
    HIKARI::GameProjectFloat3 crossToward{};
    float crossWidth = 0.0f;
    float crossSeconds = 0.0f;
    float crossReach = 0.0f;
    // この一撃が火を残す（線に限らず、表の「残す火」のどれかが付く）＝火の刃。規則は読まず、見た目（BossVisuals）
    // が読む。
    bool fire = false;
};

// 斬撃・ナイフ・剣がプレイヤーに当たった所の爆発。光のエフェクトを 1 回出し、足元の霧を 1 回外へ押す。
struct BossBlast {
    bool pushPending = false;
    bool effectPending = false;
    // 火を残す技の間に出た（剣が燃えている）。当たった所を火球にする。偽なら暗い煙の塊。
    bool fire = false;
    // プレイヤーに当たった所（direction は押した向き）。火の刃なら、火球の代わりに、体を突き抜ける炎と火花を出す。
    bool playerHit = false;
    // 爆発の後、真下の地面へ吸える煙を残す（BossWaves::AddBlast）。爆発がプレイヤーに当たった所（燃える地面の塊の側で
    // 残す）は残さない。
    bool leavesFog = true;
    // 範囲爆発の叩きつけ：当たった所の小さな爆発の代わりに、叩きつけの爆発のエフェクト（burstEffect／burstMistEffect）
    // を出し、足元の霧を burstPush で押す。atHand なら、見えている左手の真下の地面から（範囲爆発の叩きつけ）、
    // 偽なら position の真下の地面から（火の剣気が狙った所で爆ぜる時）。burstScale はエフェクトの大きさと押す半径の
    // 倍率。
    bool burst = false;
    bool atHand = false;
    float burstScale = 1.0f;
    // 炎爆の着弾（小さい火球・火の玉そのもの）：場の火の域の火球（scale。0 なら出さない）を芯にして、着弾の爆発の
    // エフェクト（Boss.fireRainImpactEffect）を position の真下の地面から effectScale の大きさで重ねる。
    bool rain = false;
    // 引爆の 1 つ：場の火の域の火球（scale。0 なら出さない）を芯にして、引爆の爆発のエフェクト（Boss.detonateEffect）を
    // position の真下の地面から effectScale の大きさで重ねる。
    bool detonate = false;
    // 軽い版のエフェクト（Boss.detonateEffectLite）にする（引爆の後ろの方。重なる数が多いと板と粒の描画が重い）。
    bool detonateLite = false;
    float effectScale = 1.0f;
    float scale = 1.0f;
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 direction{};
};

// 吸い込みで吸い取った斬撃・ナイフのうち、まだヒョウタンへ渡していない分。ボスはヒョウタンの中身を直に書き換えず、
// tick の終わりに BossSystem がまとめて渡す（煙・手応えの数・火弾の知らせ）。
struct BossCatchHandoff {
    // ヒョウタンへ入る煙（Boss.waveAbsorbSmoke・knifeAbsorbSmoke の合計）。
    float smoke = 0.0f;
    // 吸い取った数（ヒョウタンの手応え）と、そのうちの火の刃（火を残す斬撃・ナイフ。火弾の状態にする）の数。
    int count = 0;
    int fireCount = 0;
    // 吸い取った数のうちのナイフ（呑み込みの手応えを小さく見せる）。
    int knifeCount = 0;
    // 噛んだ数（この tick に吸い込みに捕まった斬撃・ナイフ）と、そのうちの火の刃、最後に捕まった所。引き込みの進み
    // （0〜1。引き込んでいる中でいちばん進んだもの）。ヒョウタンの「噛む」「引き込む」の手応えが読む。
    int bites = 0;
    int fireBites = 0;
    HIKARI::GameProjectFloat3 bitePosition{};
    float pull = 0.0f;
};

// 場の霧へ少しずつ入れる煙（斬撃の終点・ボスの通った跡・爆発の跡）。
struct BossSmokeDeposit {
    bool active = false;
    HIKARI::GameProjectFloat3 position{};
    float radius = 1.0f;
    float smokeLeft = 0.0f;
    float smokePerFrame = 0.0f;
    float rate = 0.0f;
    // 出し始めるまでの残りの tick（爆発の跡は、爆発の炎と光が消えるまで待つ。0 ならすぐ出す）。
    int waitFrames = 0;
    // 円に沿って滑らせながら出す時（輪が消えた所の残り煙）：円の中心と、1 tick に回る角度 (rad。0 は動かさない)。
    // 注入は、同じ番号の点が動いた線に沿って入るので、球の塊ではなく弧になる。
    HIKARI::GameProjectFloat3 orbitCenter{};
    float orbitStep = 0.0f;
    // まっすぐ滑らせながら出す時（斬撃の跡の横線）：1 tick に動く量（0 は動かさない）。注入は動いた線に沿って入るので、
    // 1 tick に 1 m 未満にすると線になる。
    HIKARI::GameProjectFloat3 slide{};
};

// 剣を振っている一撃（判定区間ごと）。振り抜いた瞬間に、剣先の霞の弧から斬撃を飛ばす。
struct BossSwing {
    bool active = false;
    bool released = false;
    // 振っている剣そのものの当たり。飛び立った斬撃と同じ一撃なので、当たるのは 1 回だけ。
    bool done = false;
    // 溜め（当たりの無い長い区間）の後の一刀：放つ剣気を大きくする。
    bool charged = false;
    int strike = 0;
    int samples = 0;
    float heightSum = 0.0f;
    HIKARI::GameProjectFloat3 firstOuter{};
    HIKARI::GameProjectFloat3 lastOuter{};
    // 前の tick の剣の根元（剣の当たりを、前の tick から今の tick までの間でも確かめる）。
    HIKARI::GameProjectFloat3 lastBase{};
    // 刀が正面を斬った部分（振りの後ろ waveCutShare から先）の記録。斬撃は、ここから決めた所・面で放つ。
    // 刀の線が掃いた面の法線の合計、その部分の最初の剣先、前の tick の刀の向き。
    bool cutStarted = false;
    HIKARI::GameProjectFloat3 cutNormal{};
    HIKARI::GameProjectFloat3 cutFirstOuter{};
    HIKARI::GameProjectFloat3 lastBlade{};
    // 剣先がボスの前へ一番出た時の、前への距離と刀の線（そこを過ぎた tick に斬撃を放つ）。
    float reach = -1.0e9f;
    HIKARI::GameProjectFloat3 reachBase{};
    HIKARI::GameProjectFloat3 reachOuter{};
    // 放った斬撃の id（0 は無い）。同じ一撃なので、剣と斬撃のどちらかが当たったら、もう片方は当たらない。
    uint64_t waveId = 0;
};

} // namespace Project_TD2_2
