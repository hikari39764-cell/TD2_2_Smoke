#pragma once

#include <cstddef>
#include <cstdint>

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2 {

// 第三段階の黒煙の大蛇の、規則と見た目の間で受け渡す状態。規則（SerpentRules）が毎 tick 書き、見た目（SerpentVisuals）が
// 描画のフレームで読む。見た目の側からは書かない。

// 背骨の点の枠。頭から尾へ並べる（[0] が頭）。隣の点の間は、ほぼ spineSpacing（m）。
inline constexpr size_t kSerpentSpineCapacity = 96;
// 同時に出る雷の枠（続けて来る雷の幕と、遅れて消える分）。
inline constexpr size_t kSerpentBoltCapacity = 16;
// 同時に飛ぶ霧の塊の枠。
inline constexpr size_t kSerpentMistCapacity = 4;

enum class SerpentMode : uint8_t {
    Hidden,   // いない（演出の前）
    Scripted, // 演出：決まった道筋（Data/Final の表）を頭がたどる
    Chase,    // 追跡戦：規則が逃げる道筋を作る
    Absorbed, // 締めの演出：ひょうたんの口へ、尾の先から引き込まれていく
    Staged,   // 締めの演出の吸い込みの前：頭は演出（FinalEnding）が tick ごとに決めた所を通り、体はその跡から作る
    Arena,    // 島の上の戦い：島の外周を回り、撃たれる（HP と体勢は SerpentArena）
};

struct SerpentSpinePoint {
    HIKARI::GameProjectFloat3 position{};
    // 頭がここを通ってからの秒。
    float age = 0.0f;
};

enum class SerpentBoltPhase : uint8_t {
    None,
    Charge, // 予兆：origin から target へ細い先駆けの放電が伸びる（line の雷は、全長が始めから細く見えている）
    Strike, // 落雷の瞬間（この tick に当たりを判定する）
    Fade,   // 残る光
};

struct SerpentBolt {
    SerpentBoltPhase phase = SerpentBoltPhase::None;
    // 雷の両端。追跡戦の雷（line）は、プレイヤーの道の断面を縦か横に横切る長い線で、予兆の間は断面と一緒に動く。
    // 演出の雷は、origin が大蛇の体の上、target が落ちる所。
    HIKARI::GameProjectFloat3 origin{};
    HIKARI::GameProjectFloat3 target{};
    // 当たる半分の幅（線からの距離。m）。演出の雷は、落ちる所で弾ける放電の大きさ。
    float radius = 0.0f;
    // 道の断面を横切る長い線（追跡戦）。偽なら、体から落ちる所へ落ちる雷（演出）。
    bool line = false;
    // 長い線の上で、プレイヤーのいるあたり（origin から target への割合）。見た目が、予兆の火花を集める所に使う。
    float mark = 0.5f;
    // 今の段階に入ってからの秒と、その段階の長さ（秒）。
    float phaseSeconds = 0.0f;
    float phaseLength = 0.0f;
    // 出るたびに変わる番号（見た目が、枝分かれの形の種と、一度きりの効果を出したかの印に使う）。
    uint32_t serial = 0;
    // この雷がプレイヤーに当たった。
    bool hit = false;
};

enum class SerpentMistPhase : uint8_t {
    None,
    Fly,      // 大蛇から吐かれて漂う
    Pulled,   // 吸い込みに捕まって、ひょうたんの口へ引き込まれている（pull が 0 → 1）
    Absorbed, // 入りきった tick（霧の量を足した）
    Burst,    // 吸われずにプレイヤーへ当たって弾けた
    Fade,     // 当たらず、寿命で薄れて消える
};

struct SerpentMist {
    SerpentMistPhase phase = SerpentMistPhase::None;
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 velocity{};
    // 塊の半径（m）。
    float radius = 0.0f;
    float phaseSeconds = 0.0f;
    // 引き込みの進み（0 → 1）と、引き込み始めの位置。
    float pull = 0.0f;
    HIKARI::GameProjectFloat3 pullFrom{};
    uint32_t serial = 0;
};

struct SerpentState {
    SerpentMode mode = SerpentMode::Hidden;
    // 頭の位置・進む向き・上の向き（世界座標。長さ 1）と速さ（m/秒）。
    HIKARI::GameProjectFloat3 headPosition{};
    HIKARI::GameProjectFloat3 headForward{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 headUp{0.0f, 1.0f, 0.0f};
    float speed = 0.0f;
    // 頭の見る向きと上の向き（見た目の頭の向き。長さ 1）。faceOwn の間だけ使い、それ以外は進む向き・上の向きと同じ
    // （FaceForward・FaceUp で読む）。島の上の戦いでは SerpentSway が毎 tick 書く（見る点を追う向きと、曲がる時の傾き）。
    HIKARI::GameProjectFloat3 faceForward{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 faceUp{0.0f, 1.0f, 0.0f};
    bool faceOwn = false;
    // 体の太さ（頭のすぐ後ろの半径。m）と、今の体の長さ（背骨の点が届いている長さ。m）。
    float bodyRadius = 0.0f;
    float bodyLength = 0.0f;
    // 現れ方（0 → 1。演出の噴き上がりで体が伸びて行く間も 1 でよい。消える時だけ下げる）。
    float presence = 0.0f;
    // 雷を溜めている強さ（0 → 1。体の中の光と、頭の光に使う）。
    float charge = 0.0f;
    // 吠えた tick からの秒（負は吠えていない。演出の拍 Final.Roar と、追跡戦の攻撃の始め）。
    float roarSeconds = -1.0f;
    // 演出の拍 Final.Bolt で体から雷を落としてからの秒（負は落としていない）。
    float showBoltSeconds = -1.0f;
    // 吸い込み：ひょうたんの口の位置と、口から外へ向く向き（世界。長さ 1）、流体の域を置く所（世界）、
    // 進み（0 → 1。1 で頭まで入りきった）。absorbOpen は、吸い込みの場所が決まっている間（吸い込みが始まる少し前から。
    // 見た目が、流体の域を先に出して煙を満たしておく）。
    bool absorbOpen = false;
    HIKARI::GameProjectFloat3 absorbMouth{};
    HIKARI::GameProjectFloat3 absorbAxis{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 absorbCenter{};
    float absorbProgress = 0.0f;
    // 吸い込みで、いま一気に引かれている強さ（0〜1。こらえている間は 0）。見た目が、煙の流れとひょうたんの脈に使う。
    float absorbSurge = 0.0f;
    size_t spineCount = 0;
    SerpentSpinePoint spine[kSerpentSpineCapacity]{};
    SerpentBolt bolts[kSerpentBoltCapacity]{};
    SerpentMist mists[kSerpentMistCapacity]{};
};

// 見た目の頭の向き（見る向き）と上の向き。
inline HIKARI::GameProjectFloat3 FaceForward(const SerpentState& state) {
    return state.faceOwn ? state.faceForward : state.headForward;
}
inline HIKARI::GameProjectFloat3 FaceUp(const SerpentState& state) {
    return state.faceOwn ? state.faceUp : state.headUp;
}

} // namespace Project_TD2_2
