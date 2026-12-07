#pragma once

#include <cstdio>

#include "HIKARI/Project/ProjectLog.h"
#include "HIKARI/Project/WorldView.h"
#include "BossComponent.h"
#include "../Common/FixedTick.h"
#include "../Player/Player.h"

namespace Project_TD2_2 {

struct BossIntro;
struct BossPhaseShift;
struct FinalPhase;
struct FinalEnding;

// 1 固定 tick ぶんの、ボスの処理に要るもの。参照はこの tick の中だけで使う。
struct BossFrame {
    HIKARI::WorldView& world;
    Boss& boss;
    // 同じ tick に見つかったプレイヤー（いなければ nullptr）。
    Player* player = nullptr;
    HIKARI::GameProjectFloat3 playerCenter{};
    // プレイヤーの物体（変わり目の演出が置き直す。いなければ空）。
    HIKARI::GameProjectObjectHandle playerObject{};
    float dt = FixedTick::Seconds(1);
    // ヒョウタンが吸い込み中（満杯かどうかは問わない。捕まえられるかは catchRoom も見る）。
    bool absorbing = false;
    // 飛ぶ斬撃・ナイフをあと取り込める煙の量（ヒョウタンの空きから、口へ引き込み中の分を引いた値。
    // 満杯でも吸える設定なら float の最大）。捕まえるたびに、その斬撃が入れる煙を引く（同じ tick のほかのボスとも分け
    // 合う）。nullptr は 0 と同じ。
    float* catchRoom = nullptr;
    // ヒョウタンの口の位置（捕まえた斬撃・ナイフを引き込む先）。ヒョウタンが無ければ hasMouth が偽。
    HIKARI::GameProjectFloat3 mouth{};
    bool hasMouth = false;
    // 同じ物体の登場の部品（無ければ nullptr：登場をしない）。
    BossIntro* intro = nullptr;
    // 同じ物体のフェーズの変わり目の演出の部品（無ければ nullptr：演出をしない）。
    BossPhaseShift* shift = nullptr;
    // 同じ物体の第 3 段階の入りの演出の部品（無ければ nullptr：2 本目が空になれば撃破）。
    FinalPhase* final = nullptr;
    // 同じ物体の第 3 段階の締めの演出の部品（無ければ nullptr：大蛇の頭に追い付けば撃破）。
    FinalEnding* ending = nullptr;
};

// プレイヤーの真下の、ボスの地面の高さの点（ボスから見たプレイヤーの水平の向き・距離を測る）。
inline HIKARI::GameProjectFloat3 PlayerGround(const BossFrame& frame) {
    return {frame.playerCenter.x, frame.boss.ground.y, frame.playerCenter.z};
}

namespace BossLog {

inline void Write(const char* message) { HIKARI::WriteProjectLog(HIKARI::GameProjectLogLevel::Info, "Boss", message); }

inline void Warn(const char* message) {
    HIKARI::WriteProjectLog(HIKARI::GameProjectLogLevel::Warning, "Boss", message);
}

} // namespace BossLog

// 浮く高さ、移動、溜めや技の変化、霞歩の向きに使う乱数。行動ツリーの技選びとは別の系列。
// 初期化と溜めの時刻を混ぜるときに同じ係数を使い、近い種や tick の偏りを抑える。
inline constexpr uint32_t kBossRandomSeedMix = 2654435761u;

inline float BossRandom(Boss& boss) {
    boss.random = boss.random * 1103515245u + 12345u;
    return static_cast<float>((boss.random >> 8) & 0xFFFFFFu) / 16777216.0f;
}

} // namespace Project_TD2_2
