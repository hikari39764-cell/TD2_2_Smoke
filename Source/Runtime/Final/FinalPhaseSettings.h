#pragma once

#include <array>
#include <cstddef>
#include <string>

#include "HIKARI/Project/SequenceTypes.h"
#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2 {

// 設定ではなく、第 3 段階の入りの演出の段と実行時の状態を持つ（設定の項目は FinalPhaseComponent.h）。

// 演出の段：始めの頼み → 演出の資産を流す → ゲームのカメラへ渡す → 済み（その後は追跡戦）。規則（FinalPhaseRules）が
// 固定 tick ごとに進め、見た目が読む。島の上の戦い（finalGroundFight）では、入り（資産を Final.Fight まで流す）の
// 渡しの後に戦い（Fight）、大蛇の HP が空になると逃げる（Flee）、続き（資産を Final.Fight から流す）の演技と渡しを
// 経て済み。
enum class FinalBeat { None, Begin, Show, Settle, Fight, Flee, Done };

// 演出の資産（Sequence）のイベント区間の名前で決まる拍。名前は「Final.<拍>」。時刻は資産が決め、コードは名前で読む。
enum class FinalCue {
    Stagger, // ボスが撃たれてよろめく
    Shot,    // プレイヤーが最後の一発を撃つ（ひょうたんの口からボスの胸へ、見た目だけの弾）
    Impact,  // 当たる・崖から落ちるクリップの打たれた所
    Tip,     // 体が崖の縁を越える：ここから体に放物線の落下と後ろへの回転を足す
    Gone,    // ボスが雲の中へ消える：体（骨格の体・戦いの体・刀・体の効果）を全部隠す（以後出さない）
    Rumble,  // 揺れが強まる（見た目の拍）
    Erupt,   // 黒い煙の柱が噴き上がる：大蛇が決まった道筋をたどり始める
    Roar,    // 大蛇の目が光り、吠える（roarSeconds を 0 から数える）
    Coil,    // 場の上を回る（見た目の拍）
    Bolt,    // 回っている間に、体から雷を落とす（大蛇の showBoltSeconds を 0 から数える）
    Flee,    // 逃げる（見た目の拍）
    Fight,   // 島の上の戦い：入りの演出は区間の始めで終わり、大蛇は島の外周を回り始める（続きは区間の終わりから流す）
    Summon,  // 筋斗雲が遠くから飛んで来る（まだ乗らない）
    Mount,   // 雲が足元に着いて乗る：ここからプレイヤーは Ride、筋斗雲は Riding（位置は跳ばない）
    Settle,  // カメラをゲーム（騎乗）のカメラへ戻し始め、止めていた操作を返し、大蛇を追跡戦へ
    Count
};
inline constexpr size_t kFinalCueCount = static_cast<size_t>(FinalCue::Count);

// イベント区間の時刻（演出の資産の秒。無ければ start が負）。
struct FinalCueTime {
    float start = -1.0f;
    float length = 0.0f;
};

// 骨格のクリップを流す区間（「Anim.<クリップ>」はボス、「PlayerAnim.<クリップ>」はプレイヤー）。
struct FinalClipCue {
    std::string clip;
    float start = 0.0f;
    float length = 0.0f;
};
// 1 つの資産で読むクリップの区間の数の上限（役ごと）。
inline constexpr size_t kFinalClipCueCapacity = 16;

struct FinalClipCues {
    std::array<FinalClipCue, kFinalClipCueCapacity> items{};
    size_t count = 0;
};

// レンズの効果の区間（演出の資産のイベント区間 Focus:…・Blur:…）。
struct FinalLensClip {
    float start = 0.0f;
    float length = 0.0f;
    // ピント：a0 → a1 が距離 (m)、b0 が強さ（ぼかしの倍率）。ぼかし：a0 がシャッター角 (度)、b0 が長さの上限 (画素)。
    float a0 = 0.0f;
    float a1 = 0.0f;
    float b0 = 0.0f;
    bool blur = false;
};
inline constexpr size_t kFinalLensClipCapacity = 64;
struct FinalLensClips {
    std::array<FinalLensClip, kFinalLensClipCapacity> items{};
    size_t count = 0;
};

// レンズの効果の、資産から読んだ区間と、いま掛けている強さ（黒帯・ピント・動きのぼかし。実時間で寄せる）。入りと締めの
// 演出が同じ形で持ち、FinalPhaseLens が進める。
struct FinalLensState {
    FinalLensClips clips;
    float bars = 0.0f;
    float focusWeight = 0.0f;
    float shutter = -1.0f;
    float pixels = -1.0f;
};

// レンズの効果の設定（演出の部品の項目を写したもの。入りの演出は final*、締めの演出は ending* の項目）。
struct FinalLensSettings {
    float barsAspect = 2.39f;
    float barsFadeSeconds = 0.6f;
    float focusNearBlurPixels = 9.0f;
    float focusFarBlurPixels = 12.0f;
    float focusRangeShare = 0.18f;
    float focusNearShare = 0.45f;
    float focusFarShare = 1.2f;
    float focusFadeSeconds = 0.25f;
    float motionBlurShutter = 200.0f;
    float motionBlurMaxPixels = 28.0f;
    float motionBlurBlendSeconds = 0.12f;
};

// 第 3 段階の入りの演出の実行時の状態（保存しない）。
struct FinalPhaseState {
    FinalBeat beat = FinalBeat::None;
    // いまの段に入ってからの tick。
    int frame = 0;
    // 舞台：ボスが崖の縁に立つ足元（地面の高さ）と向き（+Z が場の内）。舞台の印の物体から決めたか。
    HIKARI::GameProjectFloat3 origin{};
    float yaw = 0.0f;
    bool stageFromMarker = false;
    // 演出の資産：流している手綱、イベント区間（拍ごと）、クリップの区間、演技の長さの上限 (tick)。
    HIKARI::GameProjectSequencePlaybackHandle sequence{};
    std::array<FinalCueTime, kFinalCueCount> cues{};
    // レンズの効果：資産から読んだ区間と、いま掛けている強さ。
    FinalLensState lens;
    FinalClipCues bossClips;
    FinalClipCues playerClips;
    int showTicks = 0;
    // 規則の時計（tick ごとに読む資産の時刻）と、見た目の時計（描画のフレームで、資産の時刻の 1 歩先）。
    float ruleSeconds = 0.0f;
    float showSeconds = 0.0f;
    float sequenceSeen = -1.0f;
    float sequenceStall = 0.0f;
    bool sequenceStalled = false;
    // 規則が拍ごとに 1 度だけ済ませたか（記録・弾・落下・隠す・大蛇・雲）。
    std::array<bool, kFinalCueCount> acted{};
    // プレイヤーを置き直す頼み（舞台を決めた tick に立つ）と、置いた次の tick に足の埋まりを見る頼み。
    bool placePending = false;
    HIKARI::GameProjectFloat3 placeAt{};
    bool placeCheckPending = false;
    // 最後の一発（見た目だけ）：撃ったか、ひょうたんの口と当たる所（ボスの胸）、撃った資産の秒。
    bool shotFired = false;
    HIKARI::GameProjectFloat3 shotFrom{};
    HIKARI::GameProjectFloat3 shotTo{};
    float shotSeconds = -1.0f;
    // 落下：始めたか（Final.Tip）と、落ち始めの資産の秒。
    bool falling = false;
    float fallStart = 0.0f;
    // 雲：呼んだか、乗せたか（乗せられない状態だった時は次の tick にまた試す）。
    bool cloudSummoned = false;
    bool mounted = false;
    // 飛ばす：押された・飛ばした。
    bool skipRequested = false;
    bool skipped = false;
    // 追跡戦で大蛇の頭に追い付いて、撃破にした。
    bool won = false;
    // 島の上の戦い：続き（資産を Final.Fight から流す）に入ったか。資産に Final.Fight が無く、戦いをせずこれまでどおり
    // 追跡戦へ入るか。
    bool outro = false;
    bool fightMissing = false;
    // 確かめ用の吸い込み：始めたか、ひょうたんの口の位置と、口から外へ向く向き（世界）。
    bool testAbsorbPrepared = false;
    bool testAbsorbBegun = false;
    HIKARI::GameProjectFloat3 testAbsorbMouth{};
    HIKARI::GameProjectFloat3 testAbsorbAxis{0.0f, 0.0f, 1.0f};
    // 渡し：演出の資産が最後に見せたカメラの姿勢、混ぜ始めてからの秒、ゲームのカメラが向いておく点。
    bool filmValid = false;
    HIKARI::GameProjectFloat3 filmEye{};
    HIKARI::GameProjectFloat3 filmTarget{};
    float filmFov = 1.0f;
    float settleClock = 0.0f;
    HIKARI::GameProjectFloat3 focus{};
    // 見た目：ボスの骨格の体・プレイヤーへ演出のクリップを頼んでいるか（止める時に 1 度だけ外す）。
    bool bossClipShown = false;
    bool playerClipShown = false;
};

} // namespace Project_TD2_2
