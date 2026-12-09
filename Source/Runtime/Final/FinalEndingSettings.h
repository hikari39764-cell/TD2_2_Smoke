#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "HIKARI/Project/SequenceTypes.h"
#include "HIKARI/Project/ValueTypes.h"
#include "HIKARI/Project/VfxTypes.h"
#include "FinalPhaseSettings.h"

namespace Project_TD2_2 {

// 設定ではなく、第 3 段階の締めの演出の段と実行時の状態を持つ（設定の項目は FinalEndingComponent.h）。

// 追い撮りのぶれ（FinalChaseBlur）の実行時の状態：前のフレームに読んだカメラ（流れを出す元）と、模型に分類の印を
// 付けているか。
struct FinalChaseBlurState {
    bool hasPrevious = false;
    bool masked = false;
    HIKARI::GameProjectFloat3 eye{};
    HIKARI::GameProjectFloat3 forward{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 right{1.0f, 0.0f, 0.0f};
    HIKARI::GameProjectFloat3 up{0.0f, 1.0f, 0.0f};
    float tanHalfFov = 0.5f;
    float aspect = 16.0f / 9.0f;
};

// 演出の段：まだ → 演出の資産を流す → ゲームのカメラへ渡す → 済み。始められなかった時は Failed（追跡戦の勝ち方へ戻す。
// もう始めない）。規則（FinalEndingRules）が固定 tick ごとに進め、見た目（FinalEndingShow）が読む。
enum class FinalEndingBeat { None, Show, Settle, Done, Failed };

// 演出の資産のイベント区間の名前で決まる拍（名前は「Ending.<拍>」）。
enum class FinalEndingCue {
    Prepare, // 吸い込みの場所を知らせる（流体の域を先に出す）
    Absorb,  // 大蛇を吸い込み始める（ここから頭は表を使わない）
    Win,     // 撃破にする（無ければ資産の終わり）
    Count
};
inline constexpr size_t kFinalEndingCueCount = static_cast<size_t>(FinalEndingCue::Count);

// ひょうたんの置き方（表の g_mode）。
// Drink は両手で持ち、口をプレイヤーの口元へ向ける（頭の上に掲げて飲む間）。
enum class FinalEndingGourdMode : int { Back = 0, Free = 1, RightHand = 2, BothHands = 3, LeftHand = 4, Drink = 5 };

// 表 Data/Final/ending_tracks.csv の 1 行（60 Hz。時刻は演出の資産の秒。位置・向きは舞台の空間）。
struct FinalEndingTrackRow {
    float t = 0.0f;
    // 舞台：前へ進む速さ (m/秒)、太陽に対して決めた向きまで回った割合（0〜1）、上下のずらし (m)。
    float stageSpeed = 0.0f;
    float stageTurn = 0.0f;
    float stageY = 0.0f;
    // プレイヤーの体の中心、舞台の前に対する向き（度。左が正）、前の軸回りの傾き（度。左が下がる向きが正。横転は
    // 360 を超えて続けて書く）、雲の加速の見た目（0.5 以上で入れる）、縦の傾き（度。頭を上げる向きが正）。
    HIKARI::GameProjectFloat3 player{};
    float playerYaw = 0.0f;
    float playerBank = 0.0f;
    float playerBoost = 0.0f;
    float playerPitch = 0.0f;
    // 大蛇の頭（Ending.Absorb より前だけ使う）。
    HIKARI::GameProjectFloat3 head{};
    // ひょうたんの中心・向き（口が +Y）・大きさの倍率・置き方。
    HIKARI::GameProjectFloat3 gourd{};
    HIKARI::GameProjectQuaternion gourdRotation{0.0f, 0.0f, 0.0f, 1.0f};
    float gourdScale = 1.0f;
    FinalEndingGourdMode gourdMode = FinalEndingGourdMode::Back;
};

// 表 Data/Final/ending_bolts.csv の 1 行（見た目だけの雷。両端は舞台の空間）。
struct FinalEndingBolt {
    float strike = 0.0f;
    float charge = 0.0f;
    HIKARI::GameProjectFloat3 origin{};
    HIKARI::GameProjectFloat3 target{};
    float radius = 0.0f;
    // 大蛇へ出した。
    bool fired = false;
};

// 表 Data/Final/ending_shots.csv の弾 1 発（見た目だけ。火と煙の弾が道筋を飛び、尾の煙は世界に残る）。道筋の点は
// 舞台の空間で、その時刻の舞台で世界へ移す。
struct FinalEndingShotSample {
    float t = 0.0f;
    HIKARI::GameProjectFloat3 position{};
};
// 終わり方：そのまま消える・小さく弾ける・大きく弾ける。
enum class FinalEndingShotEnd : int { Fade = 0, Burst = 1, BigBurst = 2 };
struct FinalEndingShot {
    // 表の番号、道筋の点（samples の first から count 個）、終わり方、大きさの倍率。
    int id = 0;
    size_t first = 0;
    size_t count = 0;
    FinalEndingShotEnd end = FinalEndingShotEnd::Fade;
    float size = 1.0f;
    // 出した・飛び終えた（尾の煙だけ残っている）・片付けた。飛び終えてからの秒。
    bool launched = false;
    bool landed = false;
    bool cleared = false;
    float landedAge = 0.0f;
    HIKARI::GameProjectVfxPlaybackHandle effect{};
};

// 舞台の、ある時刻の原点（世界）と向き（ラジアン。+Z が 0、+X が正）。
struct FinalEndingStagePose {
    HIKARI::GameProjectFloat3 origin{};
    float yaw = 0.0f;
};

// 第 3 段階の締めの演出の実行時の状態（保存しない）。
struct FinalEndingState {
    FinalEndingBeat beat = FinalEndingBeat::None;
    // いまの段に入ってからの tick。
    int frame = 0;
    // 表（演出を始める時に 1 度だけ読む）。舞台の道筋は、始めた時の向きの回し分で、行ごとに積み上げておく
    // （stagePath は舞台の原点からのずれ、stageYaw は向き。どちらも表の行と同じ並び）。
    bool tablesTried = false;
    bool tablesLoaded = false;
    std::vector<FinalEndingTrackRow> rows;
    std::vector<FinalEndingBolt> bolts;
    std::vector<FinalEndingShotSample> shotSamples;
    std::vector<FinalEndingShot> shots;
    std::vector<HIKARI::GameProjectFloat3> stagePath;
    std::vector<float> stageYaw;
    // 始めた時：舞台の原点（プレイヤーの体の中心）、始めの向き、決めた向きまでの回し分（ラジアン）。
    HIKARI::GameProjectFloat3 stageOrigin{};
    float stageStartYaw = 0.0f;
    float stageTurn = 0.0f;
    bool sunFound = false;
    // 始めた時の、プレイヤーの体の中心・速度・向き（ラジアン）と、大蛇の頭の位置・速度（引き継ぎで、ここから表へ混ぜる）。
    HIKARI::GameProjectFloat3 startPlayer{};
    HIKARI::GameProjectFloat3 startPlayerVelocity{};
    float startPlayerYaw = 0.0f;
    HIKARI::GameProjectFloat3 startHead{};
    HIKARI::GameProjectFloat3 startHeadVelocity{};
    // 演出の資産：流している手綱、イベント区間（拍ごと）、プレイヤーのクリップの区間、レンズ、演技の長さの上限 (tick)。
    HIKARI::GameProjectSequencePlaybackHandle sequence{};
    std::array<FinalCueTime, kFinalEndingCueCount> cues{};
    std::array<bool, kFinalEndingCueCount> acted{};
    FinalClipCues playerClips;
    FinalLensState lens;
    FinalChaseBlurState chase;
    int showTicks = 0;
    // 規則の時計：拍を見る資産の時刻（ruleSeconds）と、固定 tick ごとに進める時刻（tickSeconds。資産の時刻は描画の
    // フレームごとにしか進まないので、体と頭を tick ごとに動かす時はこちら）。見た目の時計（showSeconds）は描画の
    // フレームの、資産の時刻の 1 歩先。
    float ruleSeconds = 0.0f;
    float tickSeconds = 0.0f;
    float showSeconds = 0.0f;
    float sequenceSeen = -1.0f;
    float sequenceStall = 0.0f;
    bool sequenceStalled = false;
    // 吸い込みを始めた（大蛇の頭は表を使わない）。吸い込みの口と軸（世界）。
    bool absorbing = false;
    HIKARI::GameProjectFloat3 absorbMouth{};
    HIKARI::GameProjectFloat3 absorbAxis{0.0f, 1.0f, 0.0f};
    // 飛ばす：押された・飛ばした。撃破にした。
    bool skipRequested = false;
    bool skipped = false;
    bool won = false;
    // 渡し：演出の資産が最後に見せたカメラの姿勢、渡しの段に入ってからの秒、ゲームのカメラが向いておく点。
    bool filmValid = false;
    HIKARI::GameProjectFloat3 filmEye{};
    HIKARI::GameProjectFloat3 filmTarget{};
    float filmFov = 1.0f;
    float settleClock = 0.0f;
    HIKARI::GameProjectFloat3 focus{};
    // 見た目：プレイヤーへ演出のクリップを頼んでいるか（止める時に 1 度だけ外す）。
    bool playerClipShown = false;
};

} // namespace Project_TD2_2
