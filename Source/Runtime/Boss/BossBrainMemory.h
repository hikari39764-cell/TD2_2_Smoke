#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Project_TD2_2 {

// 連続攻撃の判定に覚えておく命中の数。
inline constexpr size_t kBossHitMemory = 40;
// 行動ツリーの「反応の間隔」の節を、名前ごとに覚えておく数。
inline constexpr size_t kBossReactionMemory = 16;

// 「反応の間隔」1 つぶんの覚え（節の名前の欄で見分ける。同じ名前の節は間隔を分け合う）。時刻は boss.clockSeconds。
struct BossReactionMemory {
    size_t key = 0;
    // 反応の技を出した後、また反応できる時刻。
    float readySeconds = 0.0f;
    // 確率を振った後、次に振れる時刻（外れた時にすぐ振り直さない）。
    float rerollSeconds = 0.0f;
    // この反応で出した技（とコンボ）がプレイヤーに当たった時刻（当てた直後は出にくくする）。
    float hitSeconds = -1.0e9f;
};

// 技の選び方が覚えていること（行動ツリーの節が BossSelection を通して読み書きする）。
struct BossBrainMemory {
    // 直前に始動した技の行（中立の技選びで重みを減らす）。無ければ -1。
    int lastStarted = -1;
    // lastStarted を始めた時刻（秒）と、その前に始動した 2 つの行（偏りを抑える技選びで使う）。
    float lastStartedSeconds = 0.0f;
    std::array<int, 2> earlierStarted{-1, -1};
    // 大技：いま切っている HP の区切りの数と、大技を出し終えた区切りの数。
    int bigCrossed = 0;
    int bigServed = 0;
    // 大技として頼んだ行（始まるまでの間だけ）と、直前に出した大技の行。無ければ -1。
    int bigPending = -1;
    int lastBig = -1;
    // 前の大技から始動した攻撃の数（かわし返しも数え、歩きは数えない）と、次の大技までの手数（0 はまだ決めていない）。
    int movesSinceBig = 0;
    int bigTargetMoves = 0;
    // 待機中・移動中に撃たれた回数。突進系を出すと 0 に戻る。
    int moveHits = 0;
    // ボスに当たった時刻（秒）。新しいものから kBossHitMemory 個まで（輪にして使う）。
    std::array<float, kBossHitMemory> hitSeconds{};
    size_t hitCount = 0;
    size_t hitNext = 0;
    uint64_t seenHits = 0;
    // 連続攻撃へ次に反応できる時刻（秒）。
    float pressureReadySeconds = 0.0f;
    // 行動ツリーを最後に進めた時刻（秒）。木の中の時間（Wait・Cooldown）はこの差で進む。
    float thoughtSeconds = 0.0f;
    // 表に始動技としてあるのに、木に節が無い行を一度だけ知らせるための記録（表を読み直すと消す）。
    uint64_t scoredRows = 0;
    bool coverageChecked = false;
    // 木の節が出そうとして表に無かった名前（名前ごとに一度だけ知らせる）。
    std::array<size_t, 8> unknownNames{};
    size_t unknownCount = 0;
    bool treeProblemLogged = false;
    // 反応の間隔の節ごとの覚え。
    std::array<BossReactionMemory, kBossReactionMemory> reactions{};
    size_t reactionCount = 0;
    bool reactionFullLogged = false;
};

} // namespace Project_TD2_2
