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
// 巻き付きの輪の下の地面の高さを測る数（輪を等分した角度ごと）。
inline constexpr size_t kSerpentWallSamples = 48;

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
    // 雲の中で光るだけの雷（落ちる所の閃光・揺れを出さない）。島の上の戦いの、落雷の前の雲の光。
    bool quiet = false;
};

enum class SerpentMistPhase : uint8_t {
    None,
    Fly,      // 大蛇から吐かれて漂う
    Pulled,   // 吸い込みに捕まって、ひょうたんの口へ引き込まれている（pull が 0 → 1）
    Absorbed, // 入りきった tick（霧の量を足した）
    Burst,    // 吸われずにプレイヤーへ当たって弾けた
    Fade,     // 当たらず、寿命で薄れて消える
};

// 煙の塊の見た目の種類。
// プレイヤーが受けた技の種類（受けた時の画面・カメラ・振動を、技ごとに変える）。
enum class SerpentBlow : uint8_t {
    Bite,   // 噛みつき（逆吸いの噛みつきも）
    Dash,   // 突進する頭
    Bolt,   // 雷（落雷・追う雷・壁の雷・地を走る雷）
    Bomb,   // 煙火弾
    Breath, // 吐く火（当たり続ける間、繰り返す）
    Body,   // 体・壁に触れた
};

enum class SerpentMistLook : uint8_t {
    Ball, // 吐く煙弾：火を包んだ煙の玉（尾を引く）
    Wisp, // 細い煙の筋（噛みつきの刺さった所から漏れる煙、逆吸いで口へ引かれる煙）
};

struct SerpentMist {
    SerpentMistPhase phase = SerpentMistPhase::None;
    SerpentMistLook look = SerpentMistLook::Ball;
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
    // にらんだ tick からの秒（負はにらんでいない。演出の拍 Final.Glare）。
    float glareSeconds = -1.0f;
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
    // 手応え（島の上の戦い）：出すたびに増える番号と、その強さ（trauma。0〜1。見た目が、2 乗の揺れにする）。
    uint32_t impactSerial = 0;
    float impactTrauma = 0.0f;
    // 頭が地面に叩きつけられた（噛みつきが地面に刺さった）：出すたびに増える番号と、地面の所（世界）。見た目が、地を
    // 這って四方へ広がる煙と、地の霧を押しのける押しにする。
    uint32_t slamSerial = 0;
    HIKARI::GameProjectFloat3 slamAt{};
    // 頭を叩きつけた爆発（番号と所。見た目が、燃え上がるエフェクトを 1 度出す）。
    uint32_t blastSerial = 0;
    HIKARI::GameProjectFloat3 blastAt{};
    // 叩きつけの土くれ・煙・揺らぎの大きさ（頭の叩きつけが 1。突進の通り道と煙火弾の着弾は小さい）。
    float slamScale = 1.0f;
    // 落雷の前触れ：落ちる所の地面が明滅する（番号・所・落ちるまでの秒）。
    uint32_t warnSerial = 0;
    HIKARI::GameProjectFloat3 warnAt{};
    float warnSeconds = 0.0f;
    // 逆吸い：吸い込む強さ（0〜1）と口の所・口の向き（世界。長さ 1）。見た目が、内へ向かう煙の筋に使う。
    float inhale = 0.0f;
    HIKARI::GameProjectFloat3 inhaleMouth{};
    HIKARI::GameProjectFloat3 inhaleAxis{0.0f, 0.0f, 1.0f};
    // …吸い込まれる側（プレイヤーのいる所）の地面の高さ。見た目が、地面に沿って口へ流れ込む土ぼこりを置く。
    float inhaleFloor = 0.0f;
    // ブレス：吐いている強さ（0〜1）と、口先の所・吐く向き（世界。長さ 1）・届く長さ (m)。見た目が、口から噴き出す火と
    // 黒煙、その先の地面を這う煙にする。
    float breath = 0.0f;
    HIKARI::GameProjectFloat3 breathMouth{};
    HIKARI::GameProjectFloat3 breathAxis{0.0f, 0.0f, 1.0f};
    float breathReach = 0.0f;
    // …口先から、吐いた煙が地面に着く所までの長さ（吐く向きに沿って。m）。その先は地面を這う。
    float breathTouch = 0.0f;
    // …吐いた火が地面に着く所（地面の上。世界）。見た目が、ここから先へ地面を這う火の波を出す。
    HIKARI::GameProjectFloat3 breathLand{};
    // 体じゅうが燃えている強さ（0〜1。突進で横切る間。触れると当たる体の印）。
    float surge = 0.0f;
    // 巻き付きの輪の壁：立ち上がり（0〜1。0 は壁が無い）、中心（地面の高さ）と半径 (m)。
    float wallRise = 0.0f;
    HIKARI::GameProjectFloat3 wallCenter{};
    float wallRadius = 0.0f;
    // 輪の下の地面の高さ（世界の Y。角度 0 から反時計回りに kSerpentWallSamples 等分。巻き付いた時に 1 度測る）。
    float wallGround[kSerpentWallSamples]{};
    bool wallGroundKnown = false;
    // 巻き付きの動き（天へ伸びる・螺旋・叩きつけ）の間か、巻き付いた後か（見た目が、島の真ん中の域を先に出す）。
    bool coiling = false;
    bool coiled = false;
    // HP の残り（0〜1。島の上の戦いの外は 1）。見た目が、体の煙の濃さと目の明るさに使う。
    float health = 1.0f;
    // 隙（頭への命中が満額で効く間）の度合い（0〜1）。見た目が、頭を包む煙を薄くして、目と頭の中の光を出す。
    float exposed = 0.0f;
    // 頭の火の強さ（0〜1。ふだんは弱く、技の予備の間に強まり、出し切った後は弱まる）。見た目が、頭の煙の域へ入れる
    // 燃料の量に使う。
    float fire = 0.0f;
    // 予備の間（噛みつき・突進の構え、咆哮の向き直り）に上がる（0〜1）。頭の火を、ふだんの上限より強く燃え上がらせる。
    float windup = 0.0f;
    // 突きの勢い（0〜1）：飛びかかる間と、突進で地面すれすれを突き進む間。画面が頭から外へ流れる。
    float rush = 0.0f;
    // 技で頭がプレイヤーのそばへ来ている間（寄る・構える・飛びかかる・刺さる・引き抜く、逆吸い）。見た目が、体の煙の域を
    // 頭の側へ寄せる（構えた首が域の端で切れない）。
    bool headFocus = false;
    // 胴が進む速さ (m/秒)。首の構えの間は、頭ではなく胸が引きずられる速さ（頭だけが速く動く間も、胴の煙は置ける）。
    float bodySpeed = 0.0f;
    // 頭への命中：出すたびに増える番号、当たった所（世界。頭の、撃った側の面）、隙の間の命中か（偽は、煙の体に
    // 吸われた命中）、強い弾（目覚めた砲撃など）か。見た目が、当たった所の煙を吹き飛ばし、頭の中を光らせる。
    uint32_t hitSerial = 0;
    HIKARI::GameProjectFloat3 hitAt{};
    bool hitExposed = false;
    bool hitStrong = false;
    // 頭への命中か（偽は胴）。
    bool hitHead = false;
    // 強い弾を受けた直後の燃え上がり（1 → 0。体のかすかな火・中の稲光・頭の火が強まる）。
    float hitFlare = 0.0f;
    // プレイヤーが大蛇の技を受けた：出すたびに増える番号、技、打った所（世界）、押された向き（世界。長さ 1）。
    uint32_t blowSerial = 0;
    SerpentBlow blowKind = SerpentBlow::Bite;
    HIKARI::GameProjectFloat3 blowAt{};
    HIKARI::GameProjectFloat3 blowPush{0.0f, 0.0f, 1.0f};
    // 当たらずに、すぐそばへ叩きつけられた・横を突き抜けられた：番号、近さの強さ（0〜1）、その所（世界）。
    uint32_t nearSerial = 0;
    float nearPower = 0.0f;
    HIKARI::GameProjectFloat3 nearAt{};
    // 巻き付きの螺旋を降りて、もうすぐ叩きつけられる（見た目が、島の真ん中の煙の域を置く合図）。
    bool coilLanding = false;
    // 演出の動き（巻き付き・見据える構え）の間：頭が速く飛んでも首の煙が途切れないように、見た目が煙の量を速さに合わせる。
    bool presenting = false;
    // 続く地鳴りの強さ（0〜1。咆哮を浴びる間・突進の体がそばを通る間）。
    float tremor = 0.0f;
    // 巻き付きの叩きつけ：体が島へ落ちた所（地面の上）と、その数（見た目が、大きな土煙を 1 度出す）。
    uint32_t coilDustSerial = 0u;
    HIKARI::GameProjectFloat3 coilDustAt{};
    float coilDustScale = 1.0f;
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
