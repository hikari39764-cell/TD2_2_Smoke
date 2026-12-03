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

// 追跡戦の道筋（島の周りの輪）と、速さの決め方の途中。
struct SerpentChaseRuntime {
    std::vector<HIKARI::GameProjectFloat3> loop;
    std::vector<float> loopArc;
    float loopLength = 0.0f;
    // 頭にいちばん近い輪の点（前の tick の値から近くを探す）と、輪を回る向き（+1 か −1）。
    size_t nearIndex = 0;
    bool nearKnown = false;
    int direction = 1;
    // 追跡戦に入ってからの秒、頭の速さの目標、近づかれて振り切る残り（秒）、遠すぎてプレイヤーへ戻っている。
    float seconds = 0.0f;
    float targetSpeed = 0.0f;
    float surgeLeft = 0.0f;
    bool returning = false;
    // 今の tick の、プレイヤーとの距離 (m)。
    float distance = -1.0f;
    // 頭が狙っている点（確かめ用）。
    HIKARI::GameProjectFloat3 carrot{};
    // プレイヤーの体の中心の前の tick の位置と、そこから測った速度（m/秒）。
    HIKARI::GameProjectFloat3 lastPlayer{};
    bool lastPlayerKnown = false;
    HIKARI::GameProjectFloat3 playerVelocity{};
};

// 攻撃の途中。
struct SerpentAttackRuntime {
    // 次の攻撃を出す時刻（追跡戦の秒）。
    float nextSeconds = 0.0f;
    bool scheduled = false;
    uint32_t random = 0;
    // 前の攻撃（0 なし、1 雷、2 霧）。
    int lastKind = 0;
    uint32_t serial = 0;
    // 雷の出る所：体の頭からの長さ (m。予兆の間、体の同じ所に付いて動く)。
    float boltArc[kSerpentBoltCapacity]{};
    // 雷を溜める光の、撃った後の下がり。
    float chargeLevel = 0.0f;
    // 当たった後、雲を遅くする残り（秒）と、その時の速さの倍率。
    float slowLeft = 0.0f;
    float slowScale = 1.0f;
    // 確かめ用の数え。
    int boltsFired = 0;
    int boltsHit = 0;
    int mistsSpawned = 0;
    int mistsAbsorbed = 0;
    int mistsBurst = 0;
    int mistsFaded = 0;
};

// 筋斗雲の霧の消費と、尽きた後の猶予。
struct SerpentSmokeRuntime {
    // 尽きてからの秒、尽きている、猶予が切れて雲を降ろした。
    float emptySeconds = 0.0f;
    bool empty = false;
    bool forcedDown = false;
    // 使った霧の累計（確かめ用）。
    double drained = 0.0;
};

} // namespace Project_TD2_2
