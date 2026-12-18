#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "HIKARI/Game.h"
#include "BossBrainMemory.h"
#include "BossCinematicFxSettings.h"
#include "BossFireOrbState.h"
#include "BossKasumiStepSettings.h"
#include "BossMoveTable.h"
#include "BossParams.h"
#include "BossPierceState.h"
#include "BossSpinComboState.h"
#include "BossSwordPose.h"
#include "BossVisualState.h"
#include "BossWatch.h"
#include "BossWaveTypes.h"
#include "../BossBody/BossAnimBody.h"

namespace Project_TD2_2 {

enum class BossState { Idle, Act, Stunned, Dead };
enum class BossActPhase { Pre, Act, Post };

// ボス「霞武士」（Boss）の実行時の状態。保存しない・エディタに出さない。エディタで変える項目は BossComponent.h の
// Boss が持ち、Boss はこの型を継いで両方で 1 つの部品になる（項目と状態を同じファイルに書くと 800 行を超えるので分けた）。
struct BossRuntime : HIKARI::Component {
    bool initialized = false;
    // 間合いの計測を済ませた（Play の間に 1 度だけ測る）。
    bool reachProbeDone = false;
    // 戦いの流れ（Flow）が、戦いが始まるまでボスの行動を止めている間 true。技を頼まず、歩かない。
    bool held = false;
    // ゲーム全体の値（Params）へ出す HP と最大 HP（Damageable の値を、ボスの固定 tick ごとに写す）。
    float shownHealth = 0.0f;
    float shownMaxHealth = 0.0f;
    // HP の条を出すか（Boss.BarShown へ書く）。
    float shownBar = 1.0f;
    // 条に出す値の置き換え（第 3 段階の島の上の戦いの大蛇の HP・最大 HP・戦いに入ってからの秒）。barMaxHealth が 0 以下
    // なら置き換えない。勝ち負けの判定はボスの HP（shownHealth）を読むので、こちらは条に出すだけ。
    float barHealth = 0.0f;
    float barMaxHealth = 0.0f;
    float barSeconds = 0.0f;
    // 登場の演出の間か（Boss.Cinematic へ書く）。
    float shownCinematic = 0.0f;
    // ボスの名前を出すか（0：出さない、1：第一形態の名前、2：第二形態の名前。Boss.NameShown へ書く）。
    float shownName = 0.0f;
    // Boss.Phase・Boss.PhaseSeconds へ書く値（固定 tick ごとに写す）。
    int shownPhase = 1;
    float shownPhaseSeconds = 0.0f;
    // HP の条：Damageable の最大 HP を 1 本目の値にしたか。いまの条に入った時刻（秒）。変わり目の残り F
    // （0 は変わり目でない）。
    bool healthBarsReady = false;
    // シーンで決めた Damageable の最大 HP（条の値が 0 の時に分ける元）。
    float authoredHealth = 0.0f;
    float phaseStartSeconds = 0.0f;
    int phaseShiftLeft = 0;
    bool tableLoaded = false;
    BossMoveTable table;
    // 最後に読んだ表の中身。同じなら読み直さない（警告を何度も出さない）。
    BossLoadedTables loaded;
    HIKARI::GameProjectFloat3 ground{};
    float yaw = 0.0f;
    float height = 0.0f;
    // 技を始めた時の高さ（空中から続いた斬りの技が、前隙の始めに着地する元の高さ）。
    float landFrom = 0.0f;
    float floatHeight = 0.5f;
    float floatTarget = 0.5f;
    int floatTimer = 0;
    float floatClock = 0.0f;
    HIKARI::GameProjectFloat3 velocity{};
    BossState state = BossState::Idle;
    BossActPhase phase = BossActPhase::Pre;
    int stateFrame = 0;
    // この tick に stateFrame を進めた F（ふだん 1。貫通の型で駆ける間は駆ける速さで 0〜数 F。溜めの揺らぎで止める間は 0）。
    // ちょうどその F で起きることは、この幅で跨いだかで見る（跳ばした F を取りこぼさない）。
    int stateStep = 1;
    int idleFrames = 0;
    int move = -1;
    int chain = 0;
    int actFrames = 0;
    float strafe = 1.0f;
    float sideSign = 1.0f;
    // 規則の剣の向き（BossPose::Target）。固定 tick の終わりに BossSystem が 1 度だけ書き、煙・見た目・記録は
    // これを読む。tick の途中（振りの最中の BossMoveExecutor）は、状態が変わる前の向きが要るので現場で求める。
    BossSwordPose swordPose;
    HIKARI::GameProjectFloat3 stepFrom{};
    bool dashStarted = false;
    // 滑って詰め始めた F（前隙の F。滑り終えるのは前隙の終わり）。
    int slideStart = 0;
    // 瞬間突進の瞬間移動を終えた（跡の火を 1 回だけ塗る）。
    bool dashLanded = false;
    HIKARI::GameProjectFloat3 dashFrom{};
    HIKARI::GameProjectFloat3 dashTo{};
    // 範囲爆発の跳び込みの長さ (F。跳んだ時の、輪を放つまでの残り)。跳んでいる間は dashStarted、降りる道は dashFrom→dashTo。
    int leapTotal = 0;
    // 範囲爆発の跳び込みで、降り始めて着地点（dashTo）を決めた。
    bool burstDropAimed = false;
    std::vector<bool> segmentDone;
    std::array<BossSwing, 16> swings{};
    // 溜めの揺らぎ：前隙の windupHoldAt F 目で、あと windupHold F だけ構えたまま止まる。
    int windupHold = 0;
    int windupHoldAt = -1;
    // 構えの途中の変化（表の「変化先」）を、この技でもう振ったか（構えきる F で 1 回だけ）。
    bool switchRolled = false;
    // 前隙の間に当てられた回数（崩せる被弾数と比べる）。
    int windupHits = 0;
    // 追尾を止めている間（一撃を放つまで）。狙いは止めた時のプレイヤーの位置のまま。
    bool aimFrozen = false;
    HIKARI::GameProjectFloat3 aimPoint{};
    int glintFrames = 0;
    // 回し蹴りの回転（見た目の向きに足す rad）。
    float spin = 0.0f;
    // 狙いのずれのねじり（見た目の向きと刀の当たりに足す rad。yaw はプレイヤーの方のまま）。いまの角度・目標・
    // 目標を決めた斬り（-1 は無し。振っている間・向きを止めている間は、その斬りの目標を変えない）。
    float aimTwist = 0.0f;
    float aimTwistTarget = 0.0f;
    int aimTwistStrike = -1;
    bool aimTwistHeld = false;
    // Damageable の無敵を、霞歩の跳び始め・登場・変わり目の間だけ立てたか（シーンで最初から無敵にしてある時に
    // 戻しすぎない）。
    bool shieldApplied = false;
    BossKasumiStepState kasumiStepState;
    // 貫通の型の様子（駆けているか・起点・終点・進み・向き。エフェクトが読む）。
    BossPierceState pierce;
    // 回転連撃の型の様子（刀ごとの向き直り・向きを止めた時刻、刺した所）と、引爆の予定（エフェクトが読む）。
    BossSpinComboState spinCombo;
    BossDetonationState detonation;
    // 炎爆の型の火の玉の様子（集める・掲げて育つ・落ちる・着弾した所、放射の火の広がり。エフェクトが読む）。
    BossFireOrbState fireOrb;
    // いまの技のどれかの一撃が、いまのフェーズで火を残す＝この技の間は剣が燃えている。技を始めた tick に決め、
    // 待機へ戻る・打ち切られる（気絶・崩れ・撃破）まで保つ。規則は読まず、見た目（BossVisuals）が読む。
    bool bladeLit = false;
    // 吸い込みで吸い取られた斬撃・ナイフの、ヒョウタンへの渡し分（BossWaves::DeliverCatch が足し、tick の終わりに
    // BossSystem が渡して空にする）。
    BossCatchHandoff caught;
    // 気絶
    float stun = 0.0f;
    int stunCount = 0;
    // 反応の枝が頼んだ技の名前の鍵（頼んだ時に覚え、技を始めた時に reactionMoveKey へ。反応でない技を始めると 0）。
    size_t pendingReactionKey = 0;
    size_t reactionMoveKey = 0;
    // 連段の途中で気絶値が満ちた（連段が終わったらひざまずく）。次に怯みを出せる時刻（秒）。戻りの手応えを強めている。
    bool stunPending = false;
    // 怯んだ回数（見た目が怯みの始まりを知るため）。
    uint32_t flinchCount = 0;
    // 待機の怯み：数えている命中（発）、最後に数えた時刻（秒）、怯んで動けない残り (F)、次に怯める時刻（秒）、怯んだ
    // 回数（見た目が始まりを知るため）。
    float idleStaggerMeter = 0.0f;
    float idleStaggerHitSeconds = -1000.0f;
    int idleStaggerLeft = 0;
    float idleStaggerReadySeconds = 0.0f;
    uint32_t idleStaggerCount = 0;
    // 当たりの揺れ（見た目だけ。BossAnimFlinch が読む）：受け付けた命中の数、最後の命中が押す向き（世界）と、倍率を掛ける
    // 前の威力。
    uint32_t hitShakeCount = 0;
    HIKARI::GameProjectFloat3 hitShakeDirection{0.0f, 0.0f, 1.0f};
    float hitShakeDamage = 0.0f;
    float flinchReadySeconds = 0.0f;
    bool recoveryBoosted = false;
    // 規則が立て、描画フレームの手応え（BossFeedback）が使ったら消す要求（崩れ・叩きつけの爆発・斬撃を放った）。
    BossFeedbackRequests feedback;
    float stunHitSeconds = -1000.0f;
    double seenBaseDamage = 0.0;
    float clockSeconds = 0.0f;
    uint64_t tick = 0;
    // 剣気（飛ぶ斬撃）を放った数（見た目が放つ瞬間を知るため）。
    uint32_t releaseCount = 0;
    int lastPhaseNumber = 1;
    // 第 3 段階の入りの演出で、体が崖から落ちて雲の中へ消えた（以後、体も体の効果も刀の光も出さず、当たりも無い。
    // FinalPhaseRules が立てる）。
    bool bodyGone = false;
    // 第 3 段階の入りの演出で、最後の一発が当たった（Final.Impact。以後、刀の火を消す。FinalPhaseCues が立てる）。
    bool bladeQuenched = false;
    // フェーズ 2 の見た目（灼けた鎧・火の目・刀の常時の火・場の色）を、変わり目の演出の閃光まで待っている（演出が
    // 立てて閃光で下ろす。BossBodyMath::PhaseTwoLook・BossRules::IsBladeLit が読む）。
    bool phaseTwoLookPending = false;
    // 技の要求（行動ツリーや確かめ用が入れる）
    int requestedMove = -1;
    bool requestedAsCombo = false;
    BossBrainMemory brain;
    BossPlayerWatch watch;
    int sequenceCursor = 0;
    int testDamageDone = 0;
    uint32_t random = 0;
    // 斬撃と煙
    std::array<BossWave, kBossWaveCapacity> waves{};
    uint64_t nextWaveId = 1;
    std::array<BossSmokeDeposit, kBossDepositCapacity> deposits{};
    std::array<BossBlast, kBossBlastCapacity> blasts{};
    size_t blastCursor = 0;
    // 爆発の跡に残した煙の累計（煙の単位。ログ用）。
    double blastFogTotal = 0.0;
    // 煙とエフェクトの見せ方の状態（剣・胴の煙、斬撃・霧の弾・輪・爆発のエフェクト）。
    BossEffectState fx;
    // この技で霞の輪をもう出したか（回転斬り）。
    bool spinRingOut = false;
    // クリップの回転斬りの型で、次の輪を放つまでの残りの F（放つ見込みが無い間は -1）。見た目（左手に集める霧・火）が、
    // 叩きつけの拍に合わせるために読む。
    int ringCountdown = -1;
    // クリップの回転斬りの型で、最後に輪を出した当たりの番号（当たりの窓ごとに 1 つ出す。-1 はまだ）。
    int spinRingHit = -1;
    BossCinematicFxState cinematicFxState;
    // 技のクリップの刀（規則の側。PrepareSword が固定 tick の中で読む）。
    BossClipSwords clipSwords;
    // プレイヤーの位置（固定 tick ごとに書く。見た目だけが読む：近い時は胴の煙を薄くする）。
    HIKARI::GameProjectFloat3 lookTarget{};
    bool lookTargetSeen = false;
    // 補間：前の tick とこの tick の終わりに体の物体へ置いた位置と、覚えた tick の数（2 で補間できる）。
    // 固定 tick の終わりに BossTransform が書き、体の見た目が描画のフレームで間を補間する。
    HIKARI::GameProjectFloat3 tickFrom{};
    HIKARI::GameProjectFloat3 tickTo{};
    int ticksSeen = 0;
    bool fluidAccepted = true;
};

} // namespace Project_TD2_2
