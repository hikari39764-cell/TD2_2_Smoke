#pragma once

#include <array>
#include <cstddef>
#include <string>

#include "HIKARI/Game.h"
#include "HIKARI/Project/EnvironmentTypes.h"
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
    Glare,   // 島の縁の下から上がった大蛇が、プレイヤーをにらむ：目が強く光る（glareSeconds を 0 から数える）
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

// レンズの効果の区間（演出の資産のイベント区間 Focus:…・Blur:…・Chase:…）。
enum class FinalLensClipKind : uint8_t { Focus, Blur, Chase };
struct FinalLensClip {
    float start = 0.0f;
    float length = 0.0f;
    // ピント：a0 → a1 が距離 (m)、b0 が強さ（ぼかしの倍率）。ぼかし：a0 がシャッター角 (度)、b0 が長さの上限 (画素)。
    // 追い撮りのぶれ：a0 が強さ（1 で部品のシャッター角のまま）。
    float a0 = 0.0f;
    float a1 = 0.0f;
    float b0 = 0.0f;
    FinalLensClipKind kind = FinalLensClipKind::Focus;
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
    // 追い撮りのぶれの強さ（区間 Chase の強さへ実時間で寄せる。区間の外は 0）。
    float chase = 0.0f;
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

// 島の上の戦いのカメラの実行時の状態（FinalArenaCamera。保存しない）。
struct FinalArenaCameraState {
    // 前に入れた見せ方（ならしの元）と、入れたか。
    bool active = false;
    // 真上を通った後、ゆっくり追い直す残りの秒。
    float recoverLeft = 0.0f;
    bool overhead = false;
    // 最後に見えていた頭の点（縁の下に隠れた間は、ここを向いたまま）。
    HIKARI::GameProjectFloat3 lastSeen{};
    bool seen = false;
    // 振り向けの残りの秒と、前の tick の技（出し始めを見つける）。
    float glanceLeft = 0.0f;
    int lastAttack = 0;
    int lastMove = 0;
    // 確かめ用の記録の数え。
    int traceTick = 0;
};

// 島の上の戦いの巻き付きの見せ方のカット：天へ伸びる（プレイヤーの肩越しに見上げる）→ 螺旋で降りる（頭の前を飛びながら、
// 迫る顔を見る）→ 叩きつけ（輪の内の低い所から、地を滑って首をもたげる体を追う）→ 咆哮（プレイヤーの後ろの離れた所から、長い
// レンズで）→ ゲームのカメラへ戻す。
enum class FinalCoilShot { None, Rise, Wrap, Slam, Roar, Return };

// 巻き付きの見せ方の実行時の状態（FinalCoilShow。保存しない）。カットと置く所は規則の tick が決め、カメラの姿勢は
// 描画のフレームが決める。
struct FinalCoilShowState {
    // いまのカット（規則の tick が決める）と、そのカットに入ってからの秒（規則の時計）。
    FinalCoilShot shot = FinalCoilShot::None;
    float shotSeconds = 0.0f;
    // いまのカットの長さ（大蛇の動きの秒。カメラの寄り・画角の変わりをこの間に済ませる）。
    float shotLength = 1.0f;
    // この戦いで見せたか（巻き付きは 1 度だけ。大蛇が巻き付く前へ戻れば、また見せる）。
    bool shown = false;
    // プレイヤーの所（毎 tick）と、見せ始めのプレイヤーから頭への水平の向き（長さ 1）。
    HIKARI::GameProjectFloat3 player{};
    HIKARI::GameProjectFloat3 axis{0.0f, 0.0f, 1.0f};
    // 島の中心（高さはプレイヤーの所）、螺旋の回る向き（+1 が上から見て反時計回り）。
    HIKARI::GameProjectFloat3 center{};
    int direction = 1;
    // 1・2 カット目のカメラの高さの下限（カメラを置く所の下の地面から少し上。地面が見つからなければ下限なし）。
    float riseFloor = -1.0e30f;
    float wrapFloor = -1.0e30f;
    // 2 カット目の終わりの所（叩きつけの所と、高さの下限）を決めたか（大蛇が螺旋に入った後に決まる）。
    bool wrapPlanned = false;
    // 叩きつけの頭の所と、吠える所、3 カット目のカメラの所（輪の内の地面の上）。
    HIKARI::GameProjectFloat3 slamHead{};
    HIKARI::GameProjectFloat3 roarAt{};
    HIKARI::GameProjectFloat3 slamEye{};
    // 4 カット目（咆哮）のカメラの所と、そこからプレイヤーまでの水平の距離 (m)。
    HIKARI::GameProjectFloat3 roarEye{};
    float roarDistance = 25.0f;
    // 描画の側：前のフレームのカット（変わったら置き直す）、カットに入ってからの秒（描画の時計）、ならした見る点と
    // プレイヤーの所、最後に出した姿勢（戻しの元）。
    FinalCoilShot drawnShot = FinalCoilShot::None;
    float drawClock = 0.0f;
    HIKARI::GameProjectFloat3 aim{};
    HIKARI::GameProjectFloat3 anchor{};
    // 2 カット目：ならした、頭の進む向き（カメラが前を飛ぶ向き）と、額の向き。
    HIKARI::GameProjectFloat3 heading{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 brow{0.0f, 1.0f, 0.0f};
    bool lastValid = false;
    HIKARI::GameProjectFloat3 lastEye{};
    HIKARI::GameProjectFloat3 lastTarget{0.0f, 0.0f, 1.0f};
    float lastFov = 1.0f;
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
    // 第三形態の曲を上げる所（イベント区間「Music」の始め。無ければ負）と、合図を出したか。拍（FinalCue）にしないのは、
    // 島の上の戦いの入りで済ませる拍の区切り（Final.Fight まで）に関わらないようにするため。
    float musicSeconds = -1.0f;
    bool musicCued = false;
    // 第二形態の曲を消し始める所（イベント区間「MusicOut」の始めと長さ。無ければ負）と、頼みを出したか。
    float musicOutSeconds = -1.0f;
    float musicOutLength = 0.0f;
    bool musicOutCued = false;
    // 曲と環境の音を下げる区間（イベント区間「Duck.Music:…」「Duck.Ambient:…」。ShowSoundDuck が読む）。
    std::array<HIKARI::GameProjectSequenceEventClip, 8> duckClips{};
    size_t duckCount = 0;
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
    // 入りを飛ばした時に、にらむ所の手前から流し直した（咆哮の吹き飛ばしと目覚めのカットは見せる。もう一度押すと全部飛ばす）。
    bool softSkipped = false;
    // 吹き飛んで着いた tick と、ひょうたんが目覚めた tick（渡しの段に入ってからの数。−1 はまだ。場の霧を押す時刻に使う）。
    int blastLandedFrame = -1;
    int awakenIgnitedFrame = -1;
    // 目覚めのカットの今の縦の画角（ラジアン。寄りのカットと、目覚めた後の背からのカットで違う）。
    float awakenFov = 0.66f;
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
    // 入りの最後の咆哮で吹き飛ばす（島の上の戦いの入りの渡しの段）：するか、飛び始める所（いま立っている所）・着く所・飛ぶ向き
    // （水平。長さ 1）、戦いを始める所（目覚めのカットへ切る時に置き直す）と、そこで大蛇の頭が向き合う所。
    bool blast = false;
    HIKARI::GameProjectFloat3 blastFrom{};
    HIKARI::GameProjectFloat3 blastLand{};
    HIKARI::GameProjectFloat3 blastAway{1.0f, 0.0f, 0.0f};
    HIKARI::GameProjectFloat3 fightAt{};
    HIKARI::GameProjectFloat3 faceOffAt{};
    // 飛ばしたか（その時の段の F）、着いた所の土ぼこりを出したか、戦いを始める所へ置き直したか。
    bool blastThrown = false;
    int blastThrownFrame = 0;
    bool blastLanded = false;
    bool blastPlaced = false;
    // 吹き飛ぶカットのカメラ：目（規則が決める）と、描画の側がならして追う見る向き・このフレームの狙う所と画角（ラジアン）。
    HIKARI::GameProjectFloat3 blastEye{};
    HIKARI::GameProjectFloat3 blastLook{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 blastTarget{};
    float blastFov = 0.5f;
    bool blastFramed = false;
    // 吹き飛ばす咆哮の声（目覚めのカットの前に消す）。
    HIKARI::Audio::Handle blastRoar{};
    // ひょうたんの目覚めのカット：目覚めたか、このカットのカメラを出し始めたか、ひょうたんの寄りの枠を決めたか（体の中心・
    // 前の向き）、目覚めた後のカメラの高さの下限、このフレームのカメラ、ひょうたんの灯の強さ（0〜。描画の側がならす）。
    bool awakenIgnited = false;
    bool awakenCut = false;
    float awakenFloor = -1.0e30f;
    float awakenLight = 0.0f;
    bool awakenLit = false;
    bool awakenFramed = false;
    HIKARI::GameProjectFloat3 awakenCenter{};
    HIKARI::GameProjectFloat3 awakenFront{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 awakenEye{};
    HIKARI::GameProjectFloat3 awakenTarget{};
    // 見た目：ボスの骨格の体・プレイヤーへ演出のクリップを頼んでいるか（止める時に 1 度だけ外す）。
    bool bossClipShown = false;
    bool playerClipShown = false;
    // 島の上の戦いの暗さ：進み（0〜1）、色調整を送った時の進み（負は置き換えていない）、置き換える前の色調整、
    // 煙のむらが流れた量 (m)。
    float gloom = 0.0f;
    // 演出を本当に飛ばした：次の見た目の更新で、暗さを飛ばした先の値へすぐ合わせる（3 秒かけて寄せない）。
    bool gloomSnap = false;
    float gloomSent = -1.0f;
    bool gloomBaseSeen = false;
    HIKARI::GameProjectColorGrading gloomBase{};
    HIKARI::GameProjectColorGrading gloomGrading{};
    HIKARI::GameProjectFloat3 hazeDrift{};
    // 記録を 1 度だけ出したか（暗さが満ちた・霞の箱を出せなかった）。
    bool gloomFullLogged = false;
    bool gloomFogWarned = false;
};

} // namespace Project_TD2_2
