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
    Circle, // 島の外周を回る（いつでも次の動きへ移れる）
    Down,   // 崩れ：頭が島の縁へ落ちて伏せる（決めた秒の後、外周へ戻る）
    Flee,   // HP が空：空へ逃げる（戻らない）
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
    // 伏せる所（世界）。
    HIKARI::GameProjectFloat3 downAt{};
    // 確かめ用の数え。
    int hitsHead = 0;
    int hitsBody = 0;
    int downs = 0;
    float damageTaken = 0.0f;
    float testHitClock = 0.0f;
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
    // 確かめ用：いちばん大きく振れた背骨の点の、道からのずれ (m)。
    float widest = 0.0f;
};

} // namespace Project_TD2_2
