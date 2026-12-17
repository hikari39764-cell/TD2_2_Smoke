#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "HIKARI/Project/ValueTypes.h"
#include "SerpentTypes.h"

namespace Project_TD2_2 {

// 大蛇の規則だけが使う、tick をまたぐ途中の値（見た目は SerpentState だけを読む）。

// 頭が通った所の記録（背骨の元）。古い物から順に輪へ入れる。
inline constexpr size_t kSerpentTrailCapacity = 160;
struct SerpentTrailPoint {
    HIKARI::GameProjectFloat3 position{};
    // 記録した時の、大蛇の時計（秒）。
    float time = 0.0f;
};
struct SerpentTrail {
    SerpentTrailPoint points[kSerpentTrailCapacity]{};
    // 次に書く所と、入っている数。
    size_t next = 0;
    size_t count = 0;
};

// 首の構え（SerpentMotion の BeginNeck・PoseHead・EndNeck）：技の間、頭のすぐ後ろの決めた長さを「首」として扱う。首は
// 頭が通った跡をなぞらず、胸（首の付け根）から頭へ渡した、長さの決まった曲線になる（頭を引けば弧を描いてたわみ、
// 突き出せば伸び切って胸を引きずる）。構えの間は、胸が「頭が通った所の記録」の先頭になり、胴は胸の後ろを今までどおり
// たどる。
inline constexpr size_t kSerpentNeckPoints = 33;
struct SerpentNeckRuntime {
    bool active = false;
    // 首の長さ (m)。
    float length = 0.0f;
    // 胸の位置と、胸が進む向き（頭の側へ。長さ 1）。
    HIKARI::GameProjectFloat3 chest{};
    HIKARI::GameProjectFloat3 chestForward{0.0f, 0.0f, 1.0f};
    // 首の曲線の点（[0] が頭、[kSerpentNeckPoints − 1] が胸。道のりで等しく刻む）。
    HIKARI::GameProjectFloat3 points[kSerpentNeckPoints]{};
    // 構え始めの首の形（頭が通った跡。同じ刻み）と、そこから曲線へ移り切るまでの残りの秒。
    HIKARI::GameProjectFloat3 from[kSerpentNeckPoints]{};
    float blendLeft = 0.0f;
    // 首の根元と頭の後ろで、曲線が出て行く向きを上へ起こす量（0 で体の向きのまま）と、横へ逃がす量（左が正）。
    float lift = 0.0f;
    float side = 0.0f;
    // 確かめ用：解いた取っ手の長さ (m) と、曲線の長さ (m)。
    float handle = 0.0f;
    float solved = 0.0f;
};

// 決まった道筋の表（Data/Final の表。舞台の空間）。各行の時刻と位置と、行ごとの速度（前後の行の差）。
struct SerpentShowPath {
    std::vector<float> times;
    std::vector<HIKARI::GameProjectFloat3> points;
    std::vector<HIKARI::GameProjectFloat3> velocities;
    bool tried = false;
    bool loaded = false;
};

// 追跡戦の段。
enum class SerpentChaseStage : uint8_t {
    Opening, // 始め：プレイヤーが雲で付いて来るのを、距離を保って待つ（攻撃しない。待つのは決めた秒まで）
    Running, // 追う：大蛇は距離を保って逃げ、雷と霧を出す。逃げる速さの上限が時間で下がっていき、やがて追い付ける
    Caught,  // 頭に追い付いた（勝ち。攻撃をやめ、消えていく）
};

// 追跡戦の道筋（島の周りの輪）と、速さの決め方の途中。
struct SerpentChaseRuntime {
    std::vector<HIKARI::GameProjectFloat3> loop;
    std::vector<float> loopArc;
    float loopLength = 0.0f;
    // 輪を回る向き（+1 か −1）と、大蛇の蛇行の始まりの位相（rad）。
    int direction = 1;
    float weavePhase = 0.0f;
    // 追跡戦に入ってからの秒、頭の速さの目標、遠すぎてプレイヤーへ戻っている。
    float seconds = 0.0f;
    float targetSpeed = 0.0f;
    bool returning = false;
    SerpentChaseStage stage = SerpentChaseStage::Opening;
    float stageSeconds = 0.0f;
    // 今の tick の、プレイヤーとの距離 (m)。
    float distance = -1.0f;
    // 大蛇が逃げる速さの上限 (m/秒)。追う段の間、時間で下がっていく（疲れ）。霧の塊を吸われるとさらに下がり、雷を
    // 当てると boltRecoverSpeed の分だけ戻る。下がるほど、保つ距離も短くなる。
    float fleeSpeed = 0.0f;
    // 追う段が長引いたので、逃げるのをやめてプレイヤーへ向かっている（追い付かれるまで）。
    bool forcing = false;
    // 向きを変えた後、次に変えられるまでの残り（秒）。
    float reverseLeft = 0.0f;
    // プレイヤーから離れる向きへ、道筋から外す量（右・上。m。ならした値）。
    float evadeSide = 0.0f;
    float evadeUp = 0.0f;
    // 道筋の上のプレイヤー（雲に乗っている間だけ分かる。空気の壁に使う）：いちばん近い輪の点の、輪の始めからの
    // 長さ (m) と、その断面の中の位置（右が正・上が正。輪の上の点から m）。
    bool railKnown = false;
    float playerArc = 0.0f;
    float playerX = 0.0f;
    float playerY = 0.0f;
    // 雲が一度、空気の壁の中へ入った（入ってから壁を掛ける。島から飛んで来る途中は掛けない）。
    bool wallsLatched = false;
    // 頭が狙っている点（確かめ用）。
    HIKARI::GameProjectFloat3 carrot{};
    // プレイヤーの体の中心の前の tick の位置と、そこから測った速度（m/秒）。
    HIKARI::GameProjectFloat3 lastPlayer{};
    bool lastPlayerKnown = false;
    HIKARI::GameProjectFloat3 playerVelocity{};
};

// 吸い込まれる道：ひょうたんの口（長さ 0）から外へ、口の前の渦 → つなぎ → 吸い込みが始まった時の体（尾の先から頭へ）と
// 続く折れ線。体はこの線の上を、頭を外へ向けたまま口の方へ滑る。
struct SerpentAbsorbRuntime {
    std::vector<HIKARI::GameProjectFloat3> points;
    std::vector<float> arcs;
    // 線の長さ、渦が終わる所（口からの長さ）、頭がいる所（口からの長さ）とその始めの値 (m)。
    float total = 0.0f;
    float funnelArc = 0.0f;
    float headArc = 0.0f;
    float startArc = 0.0f;
    // 始めた時の体の長さ (m) と、始めてからの秒。
    float length = 0.0f;
    float seconds = 0.0f;
    // 頭まで入りきった。
    bool done = false;
};

// 攻撃を置く枠：攻撃を出した時のプレイヤーの所（origin）と、その時に飛んでいた水平の向き（forward）と右（right）。
// 雷の列・霧の塊の位置は、この枠の右への位置 x と上への位置 y で決める。枠は出した後は動かない（プレイヤーが
// 横・上下へ動けば、列・段から外れる）。前後だけは、落ちる・すれ違う時刻にプレイヤーがいる所へ合わせ続ける。
struct SerpentStrikeFrame {
    HIKARI::GameProjectFloat3 origin{};
    HIKARI::GameProjectFloat3 forward{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 right{-1.0f, 0.0f, 0.0f};
};

// 雷 1 本の置き方（枠ごと）：枠の断面を、縦（右への位置 offset で）か横（上への位置 offset で）に横切る。
enum class SerpentBoltAxis : uint8_t { None, Vertical, Horizontal };
struct SerpentBoltPlan {
    SerpentBoltAxis axis = SerpentBoltAxis::None;
    float offset = 0.0f;
    SerpentStrikeFrame frame{};
    // 落ちる断面の、枠の origin から前への長さ (m)。予兆の間は「プレイヤーが落ちる時刻にいる所」へ動かし続け、
    // 落ちる少し前に止める。
    float depth = 0.0f;
    // 演出が両端を決めた雷（枠の無い雷のうち、頭に付いて動かさない物）。
    bool pinned = false;
};

// 予約した雷の幕（同時に落ちる 1 組）。続けて来る幕は、時刻をずらして予約する。
inline constexpr size_t kSerpentVolleyCapacity = 6;
struct SerpentVolley {
    bool pending = false;
    // 出す時刻（追跡戦の秒）と、予兆の秒。
    float atSeconds = 0.0f;
    float chargeSeconds = 0.0f;
    // 縦の雷を落とす列（bit が列の番号。真ん中の列が、枠を取った時のプレイヤーの所）、横の雷を通す段（bit が段の
    // 番号。真ん中の段が、プレイヤーの高さ）。
    uint32_t lanes = 0;
    uint32_t levels = 0;
    // 枠：ownFrame なら、出す時のプレイヤーの所と向きで取り直す（追う雷）。偽なら、攻撃を始めた時の枠 frame。
    bool ownFrame = false;
    SerpentStrikeFrame frame{};
};

// 霧の塊 1 つの飛び方（枠ごと）：枠の中で、プレイヤーの前 ahead m の断面にいて、ahead が 0 になる時にプレイヤーと
// すれ違う。断面の中の位置は、吐かれた所 (fromX, fromY) から、すれ違う所 (toX, toY) へ寄る。
struct SerpentMistPlan {
    SerpentStrikeFrame frame{};
    float ahead = 0.0f;
    float aheadFrom = 0.0f;
    float aheadSpeed = 0.0f;
    float fromX = 0.0f;
    float fromY = 0.0f;
    float toX = 0.0f;
    float toY = 0.0f;
};

// 攻撃の途中。
struct SerpentAttackRuntime {
    // 次の攻撃を出す時刻（追跡戦の秒）。
    float nextSeconds = 0.0f;
    bool scheduled = false;
    uint32_t random = 0;
    // 前の攻撃の種類（SerpentAttacks の Pattern。−1 はまだ無い）。
    int lastPattern = -1;
    uint32_t serial = 0;
    SerpentBoltPlan boltPlan[kSerpentBoltCapacity]{};
    SerpentVolley volleys[kSerpentVolleyCapacity]{};
    SerpentMistPlan mistPlan[kSerpentMistCapacity]{};
    // 雷を溜める光の、撃った後の下がり。
    float chargeLevel = 0.0f;
    // 当たった後、雲を遅くする残り（秒）と、その時の速さの倍率。
    float slowLeft = 0.0f;
    float slowScale = 1.0f;
    // 最後に当たった時刻（追跡戦の秒。同じ幕の雷が 2 本当たらないように）。
    float lastHitSeconds = -1000.0f;
    // 確かめ用の数え。
    int boltsFired = 0;
    int boltsHit = 0;
    int mistsSpawned = 0;
    int mistsAbsorbed = 0;
    int mistsBurst = 0;
    int mistsFaded = 0;
};

// 島の上の戦いの動き。動きの途中で崩れ・逃げを決めない（決めるのは、いまの動きが終わった時）。
enum class SerpentArenaMove : uint8_t {
    Circle,         // 島の外周を回る（いつでも次の動きへ移れる）
    Down,           // 崩れ：頭が島の縁へ落ちて伏せる（決めた秒の後、外周へ戻る）
    Flee,           // HP が空：空へ逃げる（戻らない）
    BiteApproach,   // 噛みつき：プレイヤーの手前の、構える所へ寄る
    BiteCoil,       // …首をもたげて頭を引き、構えたまま止まる（予備）
    BiteLunge,      // …プレイヤーのいた所へ一気に飛びかかる
    BiteStuck,      // …地面に刺さり、抜こうとしてもがく（隙。漏れる煙を吸える）
    BiteSlide,      // …頭を引き抜いて振り、立て直す（隙）
    BreathMove,     // ブレス：プレイヤーに近い縁の外へ寄る
    BreathRear,     // …首をもたげて体の煙を口へ吸い寄せる（予備）
    BreathSweep,    // …黒煙を吐きながら、島の半分を横に払う
    BreathRecover,  // …吐き終えて首を戻す
    DashCoil,       // 突進：外周を回る空で首を引き、プレイヤーを見据えて溜める（予備）
    DashCross,      // …地面すれすれへ降りながら一直線に突き抜け、通り過ぎたら空へ上がる（体が後から通る）
    CoilRise,       // 巻き付き（HP が決めた割合を切った時。無敵）：打たれてのけぞり、天へまっすぐ伸びる
    CoilWrap,       // …螺旋を描いて降り、島を巻く輪に収まる
    CoilSlam,       // …体が輪に叩きつけられて煙の壁が立ち、頭が輪の内で吠える
    ReverseMove,    // 逆吸い：プレイヤーの正面の、吸う所へ寄る
    ReverseOpen,    // …首を引いて口を開ける（予備）
    ReverseInhale,  // …吸い込む（プレイヤーを引き寄せ、ひょうたんの煙を奪う。口へ撃つと強く効く。途中で打ち切らない）
    ReverseRecover, // …口を閉じて首を戻す
    RoarFace,       // 咆哮：プレイヤーへ向き直って首をもたげ、吠える（そのあと、足もとへ雷が続けて落ちる）
    Stare,          // 入りの演出の終わり：決めた所へ頭を運び、プレイヤーを見据えて構える（演出が終わらせる）
};

// 頭の道の、なめらかな区間：始めの位置と速度から、終わりの位置と速度へ、seconds 秒でつなぐ（3 次のエルミート曲線。
// どちらの端でも速度が跳ばない）。
struct SerpentGlide {
    HIKARI::GameProjectFloat3 from{};
    HIKARI::GameProjectFloat3 fromVelocity{};
    HIKARI::GameProjectFloat3 to{};
    HIKARI::GameProjectFloat3 toVelocity{};
    float seconds = 1.0f;
};

// 島の上の戦いの途中（HP・体勢・外周を回る向き）。
struct SerpentArenaRuntime {
    SerpentArenaMove move = SerpentArenaMove::Circle;
    float moveSeconds = 0.0f;
    // 外周を回る向き（+1 が上から見て反時計回り）と、頭がいる所の外周の角度（rad）。
    int direction = 1;
    float angle = 0.0f;
    // 外周の上を進んだ長さ (m。うねりの位相に使う)。
    float travelled = 0.0f;
    float health = 0.0f;
    float maxHealth = 0.0f;
    // 頭に当てた回数（崩れまでの数え。崩れに入ると 0 へ戻す）と、崩れを決めて、いまの動きが終わるのを待っている。
    int headHits = 0;
    bool downPending = false;
    // 伏せる所（世界）と、伏せる所に頭が着いたか（着いた時に手応えを出す）。
    HIKARI::GameProjectFloat3 downAt{};
    bool downLanded = false;
    // 確かめ用の数え。
    int hitsHead = 0;
    int hitsBody = 0;
    int downs = 0;
    float damageTaken = 0.0f;
    float testHitClock = 0.0f;
    // 巻き付き：HP が決めた割合を切って、いまの動きを止めて巻き付きへ入るのを待っている／入った（1 度だけ）／
    // 巻き終えて輪の内が場になった（後半）。輪の壁の立ち上がり（0 → 1）。
    bool coilPending = false;
    bool coilStarted = false;
    bool coiled = false;
    float wallRise = 0.0f;
    // 巻き付きに入ってからの秒（体を長くする）と、天へ伸びる時の撃った側から離れる向き（水平。長さ 1）。
    float coilSeconds = 0.0f;
    HIKARI::GameProjectFloat3 coilAway{1.0f, 0.0f, 0.0f};
    // 螺旋：降り始めの頭の位置、降り切る所の高さ、外周の角度、回る角（rad。回る向きを掛ける前）、始めの中心からの距離と、
    // 天へ伸びた勢いから螺旋へ入る区間。
    HIKARI::GameProjectFloat3 coilFrom{};
    float coilFloor = 0.0f;
    SerpentGlide coilEntry;
    float coilAngle = 0.0f;
    float coilSweep = 0.0f;
    float coilStartRadius = 0.0f;
    // 見据えて構える（Stare）：頭を運ぶ区間と、頭を反らす傾き（水平 1 に対する上。0 でプレイヤーを見る）。
    SerpentGlide stareGlide;
    float stareSkyward = 0.0f;
    // 叩きつけた後：地を滑る速さと落ちる速さ (m/秒)、首をもたげて吠える所までの区間、吠える所（世界）、首をもたげ始めたか、
    // 吠えたか。
    float coilSlideSpeed = 0.0f;
    float coilSlideFall = 0.0f;
    SerpentGlide coilRear;
    HIKARI::GameProjectFloat3 coilRoarAt{};
    bool coilReared = false;
    bool coilRoared = false;
    // ひるみ：強い弾を受けた後、動きを遅くする残りの秒。
    float flinchSeconds = 0.0f;
};

// 島の上の戦いの技（SerpentGround）。
enum class SerpentGroundAttack : uint8_t {
    None,
    Bolts, // 落雷：雲が光ってから、プレイヤーのいた所を通る 1 列に続けて落ちる
    Mists, // 煙弾：喉に溜めてから、黒い煙の玉を弧を描いて続けて吐く
    Bite,  // 噛みつき（動きは SerpentArenaMove の Bite…）
    Breath, // 黒煙のブレス（動きは Breath…）
    Dash,   // 島を横切る突進（動きは Dash…）
    ChaseBolts, // 追う雷（後半）：何本かが少しずつ遅れて、その時プレイヤーのいる所へ落ちる
    Reverse,    // 逆吸い（後半。動きは Reverse…）
};

// 噛みつきの種類（後半は、ためを遅らせる・刺さった所から地を走る雷が出る、が混ざる）。
enum class SerpentBiteKind : uint8_t {
    Plain,
    Delayed, // ためを遅らせる（転がりの早押しを咎める）
    Thunder, // 体が光り、刺さった所から地を走る雷が四方へ出る
};

// 落雷の出どころ（当たりの広さと強さ、記録の名前が変わる）。
enum class SerpentStrikeSource : uint8_t {
    Row,   // 落雷の列
    Chase, // 追う雷（先導を出す時に、その時プレイヤーのいる所へ向け直す）
    Wall,  // 輪の壁から内へ落ちる雷
};

// 落雷 1 本の予約。
inline constexpr size_t kSerpentGroundStrikeCapacity = 12;
struct SerpentGroundStrike {
    bool active = false;
    SerpentStrikeSource source = SerpentStrikeSource::Row;
    // 落ちる所（地面）と、雲の出る所。
    HIKARI::GameProjectFloat3 target{};
    HIKARI::GameProjectFloat3 origin{};
    // 先導を出すまでの残り秒（負は出した後）と、先導を出してから落ちるまでの残り秒。
    float delay = 0.0f;
    float strikeIn = 0.0f;
    bool leader = false;
};

// 地を走る雷 1 本（雷の噛みつき）。
inline constexpr size_t kSerpentGroundRunnerCapacity = 4;
struct SerpentGroundRunner {
    bool active = false;
    // 先端（地面の上）と進む向き（水平。長さ 1）、進んだ長さ、次の火花までの秒、前の火花の所、当たったか。
    HIKARI::GameProjectFloat3 front{};
    HIKARI::GameProjectFloat3 direction{1.0f, 0.0f, 0.0f};
    float travelled = 0.0f;
    float markClock = 0.0f;
    HIKARI::GameProjectFloat3 lastMark{};
    bool hit = false;
};

// 煙の玉 1 つの動き（SerpentState::mists と同じ枠の番号）。
enum class SerpentGroundMistKind : uint8_t {
    None,
    Held, // 口の前で溜まっている（喉のふくらみ）
    Arc,  // 弧を描いて落ちる所へ飛ぶ
    Inhale, // 逆吸いで口へ引かれる煙（見た目だけ）
};
struct SerpentGroundMistPlan {
    SerpentGroundMistKind kind = SerpentGroundMistKind::None;
    HIKARI::GameProjectFloat3 from{};
    HIKARI::GameProjectFloat3 to{};
    float seconds = 0.0f;
    float flight = 1.0f;
    float arc = 0.0f;
};

// 場に煙と火を足している所（煙火弾の着弾・噛みつきの叩きつけ）：始めの間は火球を、その後もしばらく煙の塊を出し続ける。
struct SerpentGroundFireSpot {
    bool active = false;
    HIKARI::GameProjectFloat3 position{};
    // 火球の半径と、残した火の半径 (m。0 は残していない)。大きな火球か（頭の叩きつけ）、煙の輪を広げるか。
    float radius = 0.0f;
    float pool = 0.0f;
    bool big = false;
    bool smoke = false;
    // 輪の上へ足した煙の塊の数（次に置く角を決める）。
    uint32_t puffs = 0;
    // 始めてからの秒と、次の煙の塊までの秒。
    float age = 0.0f;
    float clock = 0.0f;
};
inline constexpr size_t kSerpentFireSpotCapacity = 8;

struct SerpentGroundRuntime {
    // この tick の、続く地鳴りの強さ（0〜1。技が毎 tick 入れる）。
    float tremor = 0.0f;
    // 今出している技（終わるまで次を出さず、崩れも待つ）と、その技に入ってからの秒。
    SerpentGroundAttack attack = SerpentGroundAttack::None;
    float attackSeconds = 0.0f;
    // 戦いに入ってからの秒と、次の技を出す時刻（その秒）。
    float seconds = 0.0f;
    float nextSeconds = 0.0f;
    // 戦いの時計を止めておく残り (tick)：入りの最後の演出（咆哮の吹き飛ばし・目覚めのカット）の間は、技を出さない。演出が
    // 毎 tick 入れ直す。
    int holdTicks = 0;
    float lastBiteSeconds = -1000.0f;
    float lastBreathSeconds = -1000.0f;
    float lastDashSeconds = -1000.0f;
    uint32_t random = 0;
    SerpentGroundAttack lastAttack = SerpentGroundAttack::None;
    // 技の流れ：前の突き（噛みつき・突進）の後に吐いた煙火弾の回数、最後の突きと、それを続けた回数。
    int bombVolleys = 0;
    SerpentGroundAttack lastStrike = SerpentGroundAttack::None;
    int strikeRepeats = 0;
    // 咆哮と追う雷：前に出してから出した突きの回数、構え始めた所と向き（水平。長さ 1）、吠えたか。技が終わってから次の
    // 技までに足す秒（追う雷が落ち切るまで待つ）。
    int cycles = 1;
    HIKARI::GameProjectFloat3 roarFrom{};
    HIKARI::GameProjectFloat3 roarFacing{1.0f, 0.0f, 0.0f};
    bool roared = false;
    float extraDelay = 0.0f;
    // 吠える所へ寄り終えたか、寄り終えた時の、動きに入ってからの秒。
    bool roarArrived = false;
    float roarStart = 0.0f;
    // 落雷：予約と、雲が光る残りの秒、体の光（0〜1）。
    SerpentGroundStrike strikes[kSerpentGroundStrikeCapacity]{};
    float cloudLeft = 0.0f;
    float cloudClock = 0.0f;
    HIKARI::GameProjectFloat3 cloudAt{};
    float charge = 0.0f;
    // 煙弾：吐く残りの数と、次を吐くまでの秒。
    SerpentGroundMistPlan mists[kSerpentMistCapacity]{};
    int mistsLeft = 0;
    float mistClock = 0.0f;
    uint32_t mistSerial = 0;
    // 噛みつき：構える所・飛びかかる所・滑る向き、当たったか。
    HIKARI::GameProjectFloat3 bitePost{};
    HIKARI::GameProjectFloat3 biteTarget{};
    HIKARI::GameProjectFloat3 biteSlide{1.0f, 0.0f, 0.0f};
    HIKARI::GameProjectFloat3 biteFrom{};
    // 口先が刺さる地面の点。
    HIKARI::GameProjectFloat3 biteGround{};
    bool biteHit = false;
    SerpentBiteKind biteKind = SerpentBiteKind::Plain;
    // 構える向き（水平。プレイヤーの方。長さ 1）、飛びかかる向き（長さ 1）と今の速さ (m/秒)、首が横へ逃げる側（±1）、
    // もがいて戻された回数。
    HIKARI::GameProjectFloat3 biteFacing{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 biteDir{0.0f, 0.0f, 1.0f};
    float biteSpeed = 0.0f;
    float biteSide = 1.0f;
    int biteTugs = 0;
    // いま頭を引いている強さ（0〜1。もがきの 1 回ごとに上がって戻る。頭の火と目が、引くたびに燃え上がる）。
    float biteTug = 0.0f;
    // 寄る動き（噛みつき・ブレス・逆吸い）の秒の上限（遠くから始めた時は、届くまで延ばす）。
    float approachLimit = 0.0f;
    // 地を走る雷。
    SerpentGroundRunner runners[kSerpentGroundRunnerCapacity]{};
    // 逆吸い：吸う所、口の向き（水平。長さ 1）、奪った煙、口へ当てた数、煙の筋の時計、噛まれたか。
    HIKARI::GameProjectFloat3 reversePost{};
    HIKARI::GameProjectFloat3 reverseFacing{0.0f, 0.0f, 1.0f};
    float reverseTaken = 0.0f;
    int reverseMouthHits = 0;
    float reversePuffClock = 0.0f;
    bool reverseBit = false;
    // 連携：いまの技の後に続ける技（決めた技）と、次に必ず出す技。
    SerpentGroundAttack comboAfter = SerpentGroundAttack::None;
    SerpentGroundAttack comboNext = SerpentGroundAttack::None;
    float lastChaseSeconds = -1000.0f;
    float lastReverseSeconds = -1000.0f;
    // 輪の壁：触れた当たりを続けて入れない残りの秒、壁から落ちる雷までの秒。
    float wallGuard = 0.0f;
    float wallBoltClock = 0.0f;
    // ブレス：構える所、払いの真ん中の向き（水平。長さ 1）、いま吐いている向き、当てる・吸う時計、吸った量。
    HIKARI::GameProjectFloat3 breathPost{};
    HIKARI::GameProjectFloat3 breathAxis{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 breathDirection{0.0f, 0.0f, 1.0f};
    float breathSide = 1.0f;
    // 構え始めに見ていた向き・伏せた時に見る向き（長さ 1）、吐き終えた時の頭の位置、伏せる所（頭の位置）、落ちたか。
    HIKARI::GameProjectFloat3 breathLook{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 breathFrom{};
    HIKARI::GameProjectFloat3 breathSag{};
    bool breathLanded = false;
    // 吐いた煙が地面に着く所までの水平の距離（口から。m。吐き始めにプレイヤーがいた距離）。
    float breathTouch = 30.0f;
    float breathHitClock = 0.0f;
    float breathPuffClock = 0.0f;
    float breathTaken = 0.0f;
    int breathHits = 0;
    // 突進：構え始めた所、突き進む向き（水平。長さ 1）、頭が当たったか、通り過ぎて上がり始めたか、溜めの揺れの時計。
    HIKARI::GameProjectFloat3 dashFrom{};
    HIKARI::GameProjectFloat3 dashDirection{1.0f, 0.0f, 0.0f};
    bool dashHit = false;
    bool dashOut = false;
    float rumbleClock = 0.0f;
    // 向きを決め切ったか、決め切った時にプレイヤーがいた所、そばを通った時の揺れを出したか、前に土くれを上げてから
    // 進んだ長さ (m)、いまの速さ (m/秒)。
    bool dashLocked = false;
    HIKARI::GameProjectFloat3 dashAim{};
    bool dashPassed = false;
    float dashTrail = 0.0f;
    // 地を削った跡に火を残す：前に火を残した所（そこから次の所までを塗る）と、残し始めたか。
    HIKARI::GameProjectFloat3 dashBurnFrom{};
    bool dashBurning = false;
    SerpentGroundFireSpot fireSpots[kSerpentFireSpotCapacity]{};
    float dashNow = 0.0f;
    int breaths = 0;
    int dashes = 0;
    int dashHits = 0;
    // 体に触れた当たりを続けて入れない残りの秒。
    float contactGuard = 0.0f;
    // 口の火を強めておく残りの秒（煙弾を吐いた瞬間）。
    float flareLeft = 0.0f;
    // 手応えを最後に出した tick（同じ tick の手応えは強い方にまとめる）。
    uint64_t impactTick = 0;
    // 確かめ用の数え。
    int boltsFired = 0;
    int boltsHit = 0;
    int mistsThrown = 0;
    int mistsAbsorbed = 0;
    int mistsHit = 0;
    int bites = 0;
    int biteHits = 0;
    int contactHits = 0;
    float smokeGiven = 0.0f;
    int runnersHit = 0;
    int chaseFired = 0;
    int chaseHit = 0;
    int reverses = 0;
    int reverseBites = 0;
    float smokeStolen = 0.0f;
    int combos = 0;
    int wallHits = 0;
    int wallBolts = 0;
    int wallBoltsHit = 0;
};

// 島の上の戦いの体の動き（SerpentSway）：体を伝う波、頭の見る向き、傾き、押し出す加速、のけぞり。
struct SerpentSwayRuntime {
    // 戦いに入ってからの秒（波を少しずつ入れる）。
    float seconds = 0.0f;
    // 波の位相（rad。増えるほど波が尾へ流れる）。
    float wavePhase = 0.0f;
    // 押し出しを除いた巡航の速さ (m/秒)。
    float cruiseSpeed = 0.0f;
    // 見る向き（のけぞりを足す前。長さ 1）。
    HIKARI::GameProjectFloat3 face{0.0f, 0.0f, 1.0f};
    // 前の tick の見る向きと、ならした横の加速度（世界。曲がる内側を向く。m/秒²）。
    HIKARI::GameProjectFloat3 lastForward{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 lean{};
    // のけぞり：頭に当たってからの秒（負は無し）と、撃った側から離れる向き（水平。長さ 1）。
    float recoilSeconds = -1.0f;
    HIKARI::GameProjectFloat3 recoilAway{0.0f, 0.0f, 1.0f};
    // のけぞりの反りの始まりの強さ（反っている間に当たり直した時、その時の強さから反り直す。0〜1）。
    float recoilFrom = 0.0f;
    // のけぞりの反りの倍率（ふだんの頭への命中が 1。強い弾は大きい）。
    float recoilScale = 1.0f;
    // のけぞりの波が首を出てからの秒（負は無し。波が尾を過ぎるまでは、当たり直しても波を首へ戻さない）。
    float bumpSeconds = -1.0f;
    // その波が出る所（頭からの道のり m）と、波の幅の倍率（頭に当たった波は 1。地面に刺さった時の波は大きい）。
    float bumpStart = 0.0f;
    float bumpScale = 1.0f;
    // 首の構えの間、体を伝う波を入れない首の長さ (m。構えの首の長さへ寄せ、構えが終わるとゆっくり 0 へ戻す)。
    float poseNeck = 0.0f;
    // 確かめ用：いちばん大きく振れた背骨の点の、道からのずれ (m)。
    float widest = 0.0f;
};

} // namespace Project_TD2_2
