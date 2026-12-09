#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "HIKARI/Project/SequenceTypes.h"
#include "HIKARI/Project/ValueTypes.h"
#include "HIKARI/Project/VfxTypes.h"
#include "../Final/FinalPhaseSettings.h"

namespace Project_TD2_2 {

// 設定ではなく、開幕の演出の段と実行時の状態を持つ（設定の項目は OpeningComponent.h）。

// 演出の段：まだ → 演出の資産を流す → ゲームのカメラへ渡す → 済み。資産・表・舞台が使えない時は Failed（演出の無い
// 始まりと同じ。もう始めない）。規則（OpeningRules）が固定 tick ごとに進め、見た目（OpeningShow）が読む。
enum class OpeningBeat { None, Show, Settle, Done, Failed };

// 演出の資産のイベント区間の名前で決まる拍（名前は「Opening.<拍>」。曲の拍だけは「Music」）。
enum class OpeningCue {
    FogEnd, // 霧の塊を止める（区間の始まり）
    Punch,  // 霧を突き破る（区間の間、プレイヤーの模型の前の霧を吸って外へ押す）
    Land,   // 着地（瞬間。足元の効果と、場の霧を 1 度押す）
    Burst,  // 霧を抜ける（区間の間、抜けた所の霧を大きく消して外へ押し広げる。そこで初めて霧の向こうが見える）
    Music,  // 空島の曲を上げ始める（瞬間。着地の後。BattleMusic が無音から上げる）
    Count
};
inline constexpr size_t kOpeningCueCount = static_cast<size_t>(OpeningCue::Count);

// 表 Data/Opening/opening_tracks.csv の 1 行（60 Hz。時刻は演出の資産の秒。位置・向きは舞台の空間）。
// player はプレイヤーの物体（体の中心）の位置、rotation はその回り（単位の回りで正立・舞台の +Z を向く）。
struct OpeningTrackRow {
    float t = 0.0f;
    HIKARI::GameProjectFloat3 player{};
    HIKARI::GameProjectQuaternion rotation{0.0f, 0.0f, 0.0f, 1.0f};
};

// プレイヤーのクリップの区間の、クリップの中の流し方（PlayerAnim.<クリップ>@<始め>-<終わり>*<回数>）。区間の中で、
// クリップの進み from → to を loops 回流す（from が to より大きければ逆に流す）。
struct OpeningClipRange {
    float from = 0.0f;
    float to = 1.0f;
    int loops = 1;
};

// 速さの線の区間（Speed:<量>）。
struct OpeningSpeedClip {
    float start = 0.0f;
    float length = 0.0f;
    float amount = 0.0f;
};
inline constexpr size_t kOpeningSpeedClipCapacity = 32;

// 開幕の演出の実行時の状態（保存しない）。
struct OpeningState {
    // 場面が始まった時に、この場面で流すと決めたか（OnStart）。偽なら部品は何もしない。
    bool pending = false;
    OpeningBeat beat = OpeningBeat::None;
    // いまの段に入ってからの tick。
    int frame = 0;
    // 表（演出を始める時に 1 度だけ読む）。
    std::vector<OpeningTrackRow> rows;
    // 舞台：始めた時のプレイヤーの体の中心と向き（ラジアン。+Z が 0、+X が正）。動かない。
    HIKARI::GameProjectFloat3 stageOrigin{};
    float stageYaw = 0.0f;
    // プレイヤーの物体（体の中心）から足元までの下がり (m。模型の物体の局所の位置から始めた時に読む)。
    float feetDrop = 0.0f;
    // 演出の資産：流している手綱、イベント区間（拍ごと）、プレイヤーのクリップの区間と流し方（同じ並び）、速さの線の
    // 区間、レンズ、演技の長さの上限 (tick)。
    HIKARI::GameProjectSequencePlaybackHandle sequence{};
    std::array<FinalCueTime, kOpeningCueCount> cues{};
    std::array<bool, kOpeningCueCount> acted{};
    FinalClipCues playerClips;
    std::array<OpeningClipRange, kFinalClipCueCapacity> clipRanges{};
    std::array<OpeningSpeedClip, kOpeningSpeedClipCapacity> speedClips{};
    size_t speedClipCount = 0;
    FinalLensState lens;
    int showTicks = 0;
    // 規則の時計：拍を見る資産の時刻（ruleSeconds）と、固定 tick ごとに進める時刻（tickSeconds）。見た目の時計
    // （showSeconds）は描画のフレームの、資産の時刻の 1 歩先。
    float ruleSeconds = 0.0f;
    float tickSeconds = 0.0f;
    float showSeconds = 0.0f;
    float sequenceSeen = -1.0f;
    float sequenceStall = 0.0f;
    bool sequenceStalled = false;
    // 霧の塊の効果（Opening.FogEnd・演出の終わり・飛ばした時に止める）。
    HIKARI::GameProjectVfxPlaybackHandle fog{};
    // 着地の押しを、次の PreRender で場の霧へ 1 度送る頼み。
    bool landPushPending = false;
    // 飛ばす：押された・飛ばした。
    bool skipRequested = false;
    bool skipped = false;
    // 渡し：演出の資産が最後に見せたカメラの姿勢、渡しの段に入ってからの秒、ゲームのカメラが向いておく点。
    bool filmValid = false;
    HIKARI::GameProjectFloat3 filmEye{};
    HIKARI::GameProjectFloat3 filmTarget{};
    float filmFov = 1.0f;
    float settleClock = 0.0f;
    HIKARI::GameProjectFloat3 focus{};
    // 覆い：始められなかった時に、覆いを引っ込める時計（実時間の秒）。
    float coverClock = 0.0f;
    // 速さの線の、いま掛けている量（実時間でならす）と、流れの中心（画面の UV）。
    float speed = 0.0f;
    float speedCenterU = 0.5f;
    float speedCenterV = 0.5f;
    // 見た目：プレイヤーへ演出のクリップを頼んでいるか（止める時に 1 度だけ外す）。
    bool playerClipShown = false;
};

} // namespace Project_TD2_2
