#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "BossMoveCondition.h"

namespace Project_TD2_2 {

// 最後に読んだ表の中身（Boss::loaded）。同じなら読み直さない。保存しない。
struct BossLoadedTables {
    std::string moves;
    std::string types;
    std::string clips;
    std::string segments;
    std::string aim;
    std::string rootMotion;
};

// 動きの型。表の「動きの型」列（表示名か型の名前）で決まる。体の動かし方と斬撃の出方がこれで変わる。
enum class BossMoveType {
    Dash,
    Jump,
    SlashR,
    SlashL,
    Overhead,
    Kick,
    Knife,
    String,
    SlashH,
    SlashV,
    WalkSide,
    WalkIn,
    Backstep,
    // 霞歩：プレイヤーを見たまま、横・斜め前・斜め後ろ、またはプレイヤーの弾の線から離れる側へ 1 歩で跳ぶ
    // （攻撃中＝跳ぶ F、後隙＝着地の止まり。向き・距離・高さは表の「跳ぶ向き」「跳ぶ距離 m」「跳ぶ高さ m」）。
    // 当たりは無い。
    KasumiStep,
    // 返し横：左から右へ薙ぐ横なぎ（横なぎの型を左右に映す）。前の振りから手首で返してつなぐ速い一撃。
    SlashHR,
    // 貫通：構えてプレイヤーへ向き、「追尾を止める F」で向きと長さを決めて、クリップの進みの曲線どおりにプレイヤーを
    // 突き抜けて駆ける（BossPierce）。剣の当たりと斬撃は剣を振る型と同じ。
    Pierce,
    // 回転連撃：クリップの中で回りながら斬る連撃。刀ごとにプレイヤーへ向き直って向きを止め（BossSpinCombo）、
    // 最後の刀を地面に刺した瞬間に場の火を引爆する（BossDetonation）。剣の当たりと斬撃は剣を振る型と同じ。
    SpinCombo,
    // 炎爆：しゃがんで左手から地面の火を集め、1 つ目の当たりの窓で左手の上に火の玉が生まれ、掲げている間に育つ。
    // 2 つ目の窓で投げ、プレイヤーの方の地面へ落ちて爆ぜ、そこから火の輪が広がる（BossFireOrb）。剣は担いだまま。
    FireOrb,
    Count
};

// 斬りの技の当て方（表の「当て方」）。
enum class BossDelivery { Both, Blade, Haze };

// 霞歩の向き（表の「跳ぶ向き」の 1 項目）。左右は、ボスがプレイヤーへ向いた時のボスの左右（プレイヤーから見ると逆）。
// 弾＝プレイヤーが撃とうとしている弾の線から離れる側（線に直交する向き）。
enum class BossStepDirection { Left, Right, LeftForward, RightForward, LeftBack, RightBack, AwayFromShot };

// 「跳ぶ向き」に書ける項目の数（同じ向きを何度か書くと、その向きが選ばれやすくなる）。
inline constexpr size_t kBossStepDirectionCapacity = 8;

// 霞歩の行の値（「跳ぶ向き」「跳ぶ距離 m」「跳ぶ高さ m」）。距離・高さの空欄はボスの項目（kasumiStepDistance・
// Height）。
struct BossStepSpec {
    std::array<BossStepDirection, kBossStepDirectionCapacity> directions{};
    int directionCount = 0;
    // 0 以下は空欄（ボスの項目）。
    float distance = 0.0f;
    // 負は空欄（ボスの項目）。
    float height = -1.0f;
};

// 被弾の種類：のけぞり／吹っ飛び／最後の一撃だけ吹っ飛び。
enum class BossKnock { Flinch, Blow, LastBlow };

// 連撃の一撃の振り方。横は左右を往復、縦は上から下、袈裟・逆袈裟は斜め。
// 矢印で書いた一撃（ボスから見た斬りつける向き）：Left ←・Right → は往復せずその向き、Up ↑ は下から上、
// UpRight ↗・UpLeft ↖ は斜めに斬り上げる。↓ は Vertical、↘ は Kesa、↙ は ReverseKesa と同じ。
enum class BossStrikeDirection { Horizontal, Vertical, Kesa, ReverseKesa, Left, Right, Up, UpRight, UpLeft };

// 技の出し方。
enum class BossMoveUse {
    // 中立の技選びで始動する。発生条件に連続攻撃も書いてあれば、割り込みにも出る。
    Start,
    // コンボ先としてだけ出る（役割が「コンボ用」）。
    Combo,
    // 割り込み専用（発生条件が連続攻撃で、距離重みが空欄）。
    Interrupt,
};

// 技が地面に残す火の形（表の「残す火」列の 1 項目：線／跡／交差／池／輪／放射）。どこへいつ塗るかは BossBurnMarks。
// 線＝飛ぶ斬撃が通った地面、跡＝瞬間突進でボスが通った床、交差＝一撃の狙った所の X、池＝円、輪＝輪の終わり、
// 放射＝炎爆の着弾した所から輪と一緒に外へ伸びる線（本数はボスの項目 fireOrbRadialCount）。
enum class BossBurnShape { None, Line, Trail, Cross, Pool, Ring, Radial };

// 1 行に書ける火の数。表の 1 行に 2〜3 個あれば足りる（増やすと BossMove が大きくなるだけ）。
inline constexpr size_t kBossBurnMarkCapacity = 4;

// 「残す火」の 1 項目（形[:一撃番号][@フェーズN]）と、その「火の幅 m」「火の秒数」。
struct BossBurnMark {
    BossBurnShape shape = BossBurnShape::None;
    // 火を残す一撃（1 から数える）。0 は、その形が付くどの一撃も。
    int strike = 0;
    // このフェーズ以上の時だけ残す。
    int minPhase = 1;
    // 線・跡・交差・放射は線の幅、池は直径、輪は帯の幅 (m)。
    float width = 0.0f;
    float seconds = 0.0f;
};

// 「攻撃中」の 1 区間。hit の区間で剣を振り（斬撃を出し）、それ以外は構えや移動。
struct BossSegment {
    int length = 1;
    bool hit = false;
    int strike = 0;
    bool feint = false;
    // 移動の行：出すたびにこの範囲から長さを決める。
    int rangeMin = 0;
    int rangeMax = 0;
};

// 狙いのずれの表の 1 点：プレイヤーがこの距離 (m) にいる時、体をねじる角度（度。正がボスの右）。
struct BossAimSample {
    float distance = 0.0f;
    float degrees = 0.0f;
};

// 一撃の狙いのずれ（Data/Boss/boss_aim_offsets.csv。Tools/Verify/verify.py aim がクリップの刀から計算する）。
// clip〜fingerprint は計算した時のクリップ・長さ・当たりの窓・刀の動きの指紋（今と違えば表が古い）。
struct BossStrikeAim {
    std::vector<BossAimSample> samples;
    std::string clip;
    int clipFrames = 0;
    int start = 0;
    int end = 0;
    uint32_t fingerprint = 0;
};

// 一撃ぶんの値。連撃で別の行を参照した一撃は、その行の値が入る。
struct BossStrikeData {
    BossStrikeDirection direction = BossStrikeDirection::Horizontal;
    bool feint = false;
    float size = 0.0f;
    float speed = 0.0f;
    float homing = 0.0f;
    float step = 0.0f;
    bool blow = false;
    // 吹っ飛ばす距離 (m)。0 はプレイヤーの既定（knockbackDistance）。
    float knockDistance = 0.0f;
    int damage = 0;
    // 参照した行（-1 は参照なし）。
    int reference = -1;
    BossStrikeAim aim;
};

// クリップの水平の動きの 1 点（Data/Boss/boss_clip_root_motion.csv）。動捕で原地化して消した動きの、クリップの
// frame F までの累計：ボスの前・右へ (m) と、水平の道のり (m)。
struct BossRootSample {
    float frame = 0.0f;
    float forward = 0.0f;
    float right = 0.0f;
    float path = 0.0f;
};

// 表の 1 行を読んだ結果。F は 1/60 秒の固定 tick。
struct BossMove {
    std::string name;
    std::string role;
    std::string condition;
    std::string comboText;
    BossMoveType type = BossMoveType::SlashH;
    int pre = 0;
    int post = 0;
    int act = 0;
    std::vector<BossSegment> segments;
    std::vector<BossStrikeData> strikes;
    float size = 0.0f;
    float speed = 0.0f;
    float homing = 0.0f;
    float step = 0.0f;
    float side = 0.0f;
    // 前隙の移動（表の「前隙の移動 m」）：構えの前（振り上げの間）にプレイヤーの方へ動く距離 (m。負は後ろへ)。
    // 0 でない斬りの技は、前隙に歩き寄らない。
    float preShift = 0.0f;
    // 滑って入る（表の「滑って入る m」）：斬りの型・連撃の前隙の終わり（ボスの slideInFrames F）に、プレイヤーの
    // 手前（ボスの slideInStopDistance m）へ低く滑って詰める最長の距離 (m)。空は歩き寄る。
    float slideIn = 0.0f;
    // 前隙にその場で構える（表の「滑って入る m」に 0 と書いた斬りの技）：滑らず、歩き寄らない。
    bool holdPre = false;
    // モーション（表の「アニメーション」）：技の始めに骨格の体で流すクリップの名前（空は流さない）。
    // clipFrames はクリップの長さ (F。クリップの長さの表と区間の表から技の区切りを決めた時だけ 0 より大きい＝技の長さが
    // クリップの長さ)。
    std::string clip;
    int clipFrames = 0;
    // 表に前隙 F・攻撃中 F・後隙 F のどれかが書いてある。クリップで長さが決まる技では効かないので、知らせるのに使う。
    bool timingWritten = false;
    // クリップの水平の動き（F の順。表に無いクリップは空）。貫通の型が、駆ける速さの曲線と向きに使う。
    std::vector<BossRootSample> rootMotion;
    // 体の回転（表の「体の回転 °」）：攻撃中の振りに合わせて体ごと回る角度 (rad)。正は横斬りの振りと同じ向き
    // （右から左へ）、負は逆（右横なぎ）。振りの速さの曲線で回り、振り終わりで回りきる（刀の当たりも一緒に回る）。
    float actSpin = 0.0f;
    // 当て方（表の「当て方」）：実＝実体の刀だけで当てる（斬撃を飛ばさない。吸い込めない）、霞＝飛ぶ斬撃だけで
    // 当てる（刀そのものは当たらない。吸い込める）、実＋霞＝両方（空欄。前からの作り）。
    BossDelivery delivery = BossDelivery::Both;
    int damage = 0;
    bool damageAuto = false;
    BossKnock knock = BossKnock::Flinch;
    // 残す火（「残す火」「火の幅 m」「火の秒数」）。行そのものの値で、連撃が参照した別の行の火は持ってこない。
    // 読めなかった項目は入れない（burnMarkCount は読めた数）。
    std::array<BossBurnMark, kBossBurnMarkCapacity> burnMarks{};
    int burnMarkCount = 0;
    // 駆ける速さ（表の「駆ける速さ 倍」）：貫通の型が、向きを決めてから駆け終えるまで技の時計を進める倍。
    // 0 は空欄（ボスの pierceDashRate）。
    float dashRate = 0.0f;
    // 追尾を止める F：一撃を放つこの F 前から放つまで、ボスはプレイヤーの方へ向き直らない（0 は放つまで追う）。
    // 放つ直前に横へよければ外れる、という読み合いを作る。
    int trackStopFrames = 0;
    // 溜めの揺らぎ F：出すたびに前隙の溜め（構えたまま止まる間）へ足す F の候補。同じ確率で 1 つ。空は足さない。
    std::vector<int> windupExtras;
    // フェーズ2の溜めの揺らぎ F：フェーズ 2 の間はこちらの候補を使う（空ならフェーズ 1 と同じ windupExtras）。
    // 遅らせる変化はローリングの無敵（15 F）と重ならない長さ（16 F 以上）にし、0 を多く書いて少なく使う。
    std::vector<int> windupExtrasPhase2;
    // 崩せる被弾数：前隙（溜めを含む）の間にこれだけ当てられると技が崩れ、気絶する。0 は崩れない。
    int breakHits = 0;
    // 「吹っ飛びの距離 m」：この技の斬撃が吹っ飛ばす距離。空欄は 0（プレイヤーの既定）。
    float knockDistance = 0.0f;
    // 構えの途中の変化（「変化先」「変化確率%」「変化の前隙 F」）：構えきる F に switchChance %の確率で、変化先の技へ
    // 切り替える。切り替える先は、変化先の行の前隙を switchPre F にした行（表を読む時に末尾へ足す。
    // 名前は「<変化先>（変化）」、
    // 行動ツリーの技選びには出ない）で、switchMove がその行（-1 は変化しない）。
    std::string switchText;
    float switchChance = 0.0f;
    int switchPre = 0;
    int switchMove = -1;
    // 距離重み（空欄は -1）とコンボ確率（空欄は -1）。どちらも技の選び方（行動ツリー）が使う。
    float distanceWeight = -1.0f;
    float comboChance = -1.0f;
    bool comboOnly = false;
    BossMoveUse use = BossMoveUse::Start;
    // 発生条件を読んだもの。
    BossMoveCondition when;
    // コンボ先の行（「コンボ先」の名前に合う行。1 つの名前が何行にも合えば全部）と、それぞれの重み（「名前:重み」の数。
    // 書いていなければ 1）。コンボする時は、出せる候補の中から重みに比例した確率で 1 つ選ぶ。
    std::vector<int> comboTargets;
    std::vector<float> comboWeights;
    // 霞歩の向き・距離・高さ（型が霞歩の行と、避けながら斬る行が使う）。
    BossStepSpec kasumiStep;
    // 避けながら斬る：剣を振る型（横斬り・縦斬りなど）で「跳ぶ向き」がある行。前隙の始めの evadeStepFrames F に、
    // 霞歩と同じ考えで決めた先（弾の線から離れる側など）へ滑ってから斬る。
    bool sidestep = false;
    int hitCount = 0;
    // 実行器が動かせる型か。動かせない型の行は読み込むが、出そうとすると断る。
    bool executable = false;
    std::vector<std::string> warnings;
};

// 表を読むときに使う共通の値（ボスのコンポーネントの項目）。
struct BossTiming {
    int swingFrames = 10;
    int gapSmallFrames = 10;
    int gapMediumFrames = 20;
    int gapLargeFrames = 44;
    int followFrames = 6;
    int feintFrames = 24;
    int kamaeFrames = 20;
    int raiseFrames = 12;
    int swingInFrames = 6;
    float damageBase = 6.0f;
    float damagePerFrame = 0.15f;
};

// 動きの型の既定値（Data/Boss/kasumi_bushi_move_types.csv の 1 行）。表の空欄はこの値になる。
struct BossTypeDefaults {
    std::string label;
    int pre = 0;
    std::string act;
    int post = 0;
    float size = 0.0f;
    float speed = 0.0f;
    float homing = 0.0f;
    float step = 0.0f;
    bool loaded = false;
};

// 攻撃中の列には、当たりの区間「30F/5F/35F」、連撃「小横/大縦/中遅横」、移動「40~100F」を書ける。
class BossMoveTable final {
public:
    // 型の既定値の表を読む。読めない行は warnings に入れて飛ばす。
    bool LoadTypes(std::string_view csv, std::vector<std::string>& warnings);
    // 技の表を読む。先に LoadTypes を済ませておく。読めない値は行の warnings に入れ、既定値で動かす。
    bool LoadMoves(std::string_view csv, const BossTiming& timing, std::vector<std::string>& warnings);
    const std::vector<BossMove>& GetMoves() const { return moves_; }
    // モーションの技の区切り：LoadMoves の後に、クリップの長さの表（クリップ, 長さ F）と区間の表（技, 当たりの始め F,
    // 当たりの終わり F, 向き）を読み、アニメーションの列がある技の前隙・攻撃中・後隙をクリップの長さで決め直す。
    // 前隙＝最初の当たりの始めまで、当たりと間は区間の表どおり、後隙＝最後の当たりの終わりからクリップの終わりまで。
    void ApplyClips(std::string_view clipsCsv, std::string_view segmentsCsv, std::vector<std::string>& warnings);
    // 狙いのずれの表（技, 斬り, 距離 m, 狙いのずれ °, 当たりの始め F, 当たりの終わり F, クリップ,クリップの長さ F,
    // 指紋）を ApplyClips の後に読み、一撃の aim に入れる。計算した時のクリップ・長さ・当たりの窓が今と違う一撃は、
    // 表が古いと warnings に入れる（値はそのまま使う）。刀の動きの指紋は BossAnimBody::CheckAimFingerprints。
    void ApplyAim(std::string_view csv, std::vector<std::string>& warnings);
    // クリップの水平の動きの表（クリップ, F, 前 m, 右 m, 進み m）を読み、同じクリップを流す技の rootMotion に入れる。
    // 貫通の型でクリップの行が無い技は warnings に入れる（一定の速さで駆ける）。
    void ApplyRootMotion(std::string_view csv, std::vector<std::string>& warnings);
    // 一撃の、プレイヤーが distance m にいる時の狙いのずれ（度。正がボスの右）。表の点の間は補間、端の外は端の値、
    // 無ければ 0。
    static float AimDegrees(const BossStrikeData& strike, float distance);
    // 名前が完全に一致する行。無ければ -1。
    int Find(std::string_view name) const;
    static const char* TypeKey(BossMoveType type);
    // 残す火の形の名前（ログ用。none／line／trail／cross／pool／ring）。
    static const char* BurnKey(BossBurnShape shape);
    static bool IsMoveType(BossMoveType type);
    // 剣を振る型（振っている間に斬撃をかたどり、振り抜いた瞬間に飛ばす）。
    static bool IsSwingType(BossMoveType type);
    // 実行器が動かせる型（いまは全部の型）。
    static bool IsExecutable(BossMoveType type);
    // 斬り番号が範囲外なら、近い方の端の一撃を使う。
    static const BossStrikeData& Strike(const BossMove& move, int strike);

private:
    BossTypeDefaults types_[static_cast<int>(BossMoveType::Count)];
    std::vector<BossMove> moves_;
};

} // namespace Project_TD2_2
