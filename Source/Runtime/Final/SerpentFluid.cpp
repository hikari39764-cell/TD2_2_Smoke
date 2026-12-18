#include "SerpentFluid.h"

#include <algorithm>
#include <cmath>

#include "../Common/FluidChannels.h"
#include "../Common/FluidSubmit.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "SerpentBodyModels.h"
#include "SerpentHash.h"
#include "SerpentSpinePath.h"

namespace Project_TD2_2 {
namespace {

using namespace VectorMath;

// 送り物の番号（同じ番号は前のフレームの物を置き換え、動いた分を掃いて入れる）。
constexpr uint64_t kHeadId = 1u;
constexpr uint64_t kBodyBase = 10u;
constexpr uint64_t kFlashBase = 40u;
constexpr uint64_t kBoltBase = 44u;
constexpr uint64_t kBreachBase = 60u;
constexpr uint64_t kBowBase = 80u;
constexpr uint64_t kBoltBurstBase = 90u;
constexpr uint64_t kPopBase = 100u;
constexpr uint64_t kBreachOpenId = 110u;
constexpr uint64_t kMouthId = 120u;
constexpr uint64_t kHeadOpenId = 121u;
// 吸い込み：煙の筋・口の吸い込み・口へ引く力・回す力。
constexpr uint64_t kWispBase = 130u;
constexpr uint64_t kSinkId = 150u;
constexpr uint64_t kPullBase = 151u;
constexpr uint64_t kSwirlBase = 156u;
// 輪の壁：滑る源の煙、割れ目の光、叩きつけた所から両側へ走る割れ目（それぞれ kWallSeepLimit・片側 kWallRunLimit まで）。
constexpr uint64_t kWallBase = 170u;
constexpr uint64_t kWallGlowBase = 184u;
constexpr uint64_t kWallRunBase = 198u;
constexpr int kWallSeepLimit = 12;
// 輪の内側へ漂う壁の煙を消す球。
constexpr uint64_t kWallDrainId = 205u;
// 頭が地面に叩きつけられた時：外へ滑る源（kSlamLimit まで）、真ん中の湧き出し、地の霧を押しのける押し。
constexpr uint64_t kSlamBase = 220u;
constexpr uint64_t kSlamSwellId = 229u;
constexpr uint64_t kSlamFogId = 230u;
constexpr int kSlamLimit = 8;
// 外へ滑る源を、地面からこの高さに置く (m)。
constexpr float kSlamLift = 0.5f;
// 逆吸い：口が地の霧を吸い込む力、口の前の霧を口へ引く力。
constexpr uint64_t kInhaleSinkId = 210u;
// 隙の間に頭の中へ灯す熱い煙、頭への命中の押しと光。
constexpr uint64_t kExposeCoreId = 240u;
constexpr uint64_t kHitFlashId = 242u;
// 頭の中に灯す熱い煙を置く所（煙の頭の形のモデルの 1 単位。横・上・前。両目の間の奥）と、命中で光る熱い煙の球の
// 半径（hitBurstRadius に対する割合）。
constexpr Vec3 kExposeCoreAt{0.0f, 0.15f, 0.9f};
constexpr float kHitFlashShare = 0.4f;
// 頭の火：燃料を入れる点（煙の頭の形のモデルの 1 単位。モデルの原点から前・上・横へ。頭は後ろ −1.1 から鼻先 2.4、
// 半幅 1.35、上 0.9・下 −0.9）と、球の大きさ・量の倍率。口の線に沿って、鼻先の下に 1 つ・両側の唇に 2 つ・口の端に
// 2 つ、頭の上から首の後ろへ（たてがみ）5 つ。吠えた後に火が強いままの秒。たてがみの火が後ろへ流れる速さ（上へ昇る
// 速さに対する割合）。
constexpr uint64_t kFireBase = 250u;
struct FirePoint {
    float forward;
    float up;
    float side;
    float size;
    float amount;
    bool crest;
};
constexpr FirePoint kFirePoints[] = {
    {2.15f, -0.4f, 0.0f, 0.8f, 1.0f, false},   {1.55f, -0.5f, 0.55f, 0.9f, 1.0f, false},
    {1.55f, -0.5f, -0.55f, 0.9f, 1.0f, false}, {0.8f, -0.4f, 1.05f, 0.9f, 0.8f, false},
    {0.8f, -0.4f, -1.05f, 0.9f, 0.8f, false},  {0.2f, 0.9f, 0.0f, 0.9f, 0.8f, true},
    {-0.3f, 0.94f, 0.0f, 1.0f, 1.0f, true},    {-0.8f, 0.94f, 0.0f, 1.1f, 1.0f, true},
    {-1.3f, 0.9f, 0.0f, 1.1f, 0.9f, true},     {-1.9f, 0.8f, 0.0f, 1.0f, 0.7f, true},
};
constexpr float kRoarFireSeconds = 1.5f;
// ブレス：口先（煙の頭の形のモデルの 1 単位。横・上・前）と、火・黒煙・先の火を入れる所の間（頭の大きさに対する倍率）。
constexpr uint64_t kBreathJetBase = 262u;
// 体のかすかな火（熱い煙を入れる枠）。
constexpr uint64_t kEmberBase = 270u;
constexpr Vec3 kBreathMouthAt{0.0f, -0.35f, 2.25f};
constexpr float kBreathSmokeAhead = 0.7f;
constexpr float kBreathFarAhead = 1.9f;
// ブレスの流れのエフェクトを、吐き終えてから残す秒（黒煙の粒の寿命より長く）。
constexpr float kBreathLingerSeconds = 3.6f;
// 逆吸いの、口へ流れ込む土ぼこりのエフェクト：向ける地面の点の、地面からの高さ (m)。
constexpr float kInhaleFlowLift = 1.0f;
// 逆吸いで吸っている間、口の線の火を口の奥へ引き込む速さ（ふだん噴き出す速さに対する割合）。
constexpr float kInhaleFireBack = 0.6f;
// たてがみの火は絶えず入るので、後ろへ流す速さを大きくすると、頭の上の煙をいつも後ろへ運び、頭の形が崩れる。
constexpr float kCrestBackShare = 0.6f;
// 頭の火が顔の方へ燃え広がり始める火の強さ（これより弱い間は、後ろ頭だけ）。
constexpr float kFireSpreadFrom = 0.45f;
constexpr uint64_t kInhalePullBase = 211u;
constexpr int kWallRunLimit = 3;
// 走る割れ目が通った所から、壁の源の煙が出始めるまでのぼかし（ラジアン）。
constexpr float kWallRunEdge = 0.35f;
// 輪の壁の源を、地面からこの高さに置く (m)。割れ目の光は、もっと地面すれすれ。
constexpr float kWallSeepLift = 0.4f;
constexpr float kWallGlowLift = 0.15f;
// 弱った体の穴になる節を決める種。
constexpr uint32_t kHoleSeed = 0x4f1e7a2du;
// 弱った時の穴を空ける節と、体の中の稲光を入れる所は、体の前の方だけ（頭からの、長さに対する割合）。後ろは細くて
// 煙が薄いので、穴や熱い煙が入ると、体が透けて見える。
constexpr float kHoleFrontShare = 0.7f;
constexpr float kFlashFrontShare = 0.65f;
// 体から煙を噴き出させる送り物を使い回す数。
constexpr uint32_t kPopSlots = 3u;
// 頭の進んだ道のりを巻き戻す長さ (m。数が大きくなって刻みが粗くならないように)。
constexpr float kTravelWrap = 4096.0f;
// 体に付いて動く域の狙いを、背骨の上でならす点の数。
constexpr int kAnchorSamples = 8;

// 頭のすぐ後ろで、煙を外へ押しのける点の数。
constexpr int kBowPoints = 3;
// 頭がこの速さの時に、押しのける煙がいちばん強い (m/秒)。
constexpr float kBowFullSpeed = 30.0f;
// こぶのうち、煙をほとんど入れない物の割合と、その時の濃さ（倍率）。
constexpr float kLumpGapShare = 0.22f;
constexpr float kLumpGapAmount = 0.3f;
// 頭が置く煙の球を、こぶの向きへずらす距離（頭の半径に対する倍率。大きいと、目の前に煙が掛かる）。
constexpr float kHeadLean = 0.25f;
// 体から煙を噴き出させる所は、頭からこれより後ろ（体の半径に対する倍率。頭のすぐ後ろは崩さない）。
constexpr float kPopClearRadii = 4.0f;
// 雲海を破った所から飛び出す点：いちばん遅い点の道のり（いちばん速い点に対する割合）と、進んだ道のりに対する上がり方の
// 幅。
constexpr float kBreachFarLow = 0.4f;
constexpr float kBreachRiseLow = 0.3f;
constexpr float kBreachRiseHigh = 1.4f;
// …点ごとの向きのずれ（点の間隔に対する割合）と、いちばん細い点の太さ（いちばん太い点に対する割合）。
constexpr float kBreachAngleVary = 0.42f;
constexpr float kBreachSizeLow = 0.5f;
// 煙を入れる時に付ける、ごく小さい速さ。域の流れを弱めるのは資産の drag だけで、体に付いて動く域と頭の域は弱く、
// 舞台の域は 0 なので、一度付いた流れは何秒も（舞台の域では演出の間ずっと）残って、後から入れた煙を吹き散らす
// （同じ設定でも、流すたびに煙の形が変わる）。速さの付いた注入は、球の中の流れを
// その速さへ寄せる（速さが 0 の注入は流れに触れない）ので、ほぼ止まった速さを付けて送ると、煙を置く所の風が止まる。
constexpr Vec3 kStill{0.0f, 0.001f, 0.0f};
// 雲海を破った所：煙が広がる先を、先に開けておく球（煙はほとんど足さない。流体は「煙があり得る所」だけを解くので、
// 速い煙がまだ解いていない所へ入ると、そこで四角く切れて消える）。根元からの高さと半径（噴き出す輪の半径に対する倍率）、
// 強さ。
constexpr float kBreachOpenHeight = 0.7f;
constexpr float kBreachOpenRadius = 3.2f;
constexpr float kBreachOpenStrength = 0.01f;
// 頭が置く煙の球の半径と、頭の中心から後ろへ下げる距離（どちらも頭の半径に対する倍率）。下げるほど顔が煙から出る。
constexpr float kHeadCoreRadius = 0.6f;
constexpr float kHeadCoreBack = 0.3f;

// 中の実体がある時の頭：頭を包む煙を置く 4 つの点（頭の上・両頬・鼻先。頭の中心から前・上・横へ）と球の半径、口の煙を置く所
// （頭の中心から前へ・上へ）と球の半径（どれも「煙の頭の基準の大きさ」coreHeadScale に対する倍率。モデルの大きさとは
// 別で、モデルを替えても煙の形は変わらない）。モデルの目には球の芯を重ねない（煙の縁から光らせる）。煙はその場に置く
// （頭と一緒に進む速さを付けると、太い風の筋が通り道に残り、後から入れた体の煙を吹き散らす。域の流れは弱くしか
// 弱まらない・舞台の域ではまったく弱まらないので、付けた速さは何秒も残る）。
// 置いた煙は、球が通り過ぎた後で濃くなる。点を頭の後ろ寄りに置くと、煙が濃くなるのは頭が通り過ぎた後で、鼻面が
// いつも煙の外に出る。それぞれの点は、覆いたい所より前へ出して置く（煙の鼻先は 3.1、額は 1.0）。
// 置き方は 2 通りを持ち、coreHeadCover で間を取る。
// 「開」：頭の上にかぶせ、鼻筋に細く流し、両頬の後ろを包む（目と鼻面の皮は、煙の下の縁から出る）。
// 「閉」：鼻先まで、頭をすっぽり包む（目も皮も煙の中）。
constexpr int kWrapPoints = 4;
constexpr float kWrapSide[kWrapPoints] = {0.0f, 1.0f, -1.0f, 0.0f};
struct WrapSet {
    float forward[kWrapPoints];
    float up[kWrapPoints];
    float side;
    float radius[kWrapPoints];
};
constexpr WrapSet kWrapOpen{{1.5f, 0.6f, 0.6f, 3.2f}, {1.05f, -0.75f, -0.75f, 0.55f}, 0.9f, {0.95f, 0.7f, 0.7f, 0.55f}};
constexpr WrapSet kWrapFull{{1.5f, 1.6f, 1.6f, 3.7f}, {0.8f, -0.4f, -0.4f, 0.1f}, 1.0f, {1.0f, 0.8f, 0.8f, 0.95f}};
constexpr float kMouthForward = 1.5f;
constexpr float kMouthUp = -0.5f;
constexpr float kMouthRadius = 0.5f;
// 中の実体がある時に、体に貼り付く煙の温度へ掛ける倍率（高く昇らせず、背に沿って後ろへ流す）。
constexpr float kCoatHeat = 0.5f;
// 頭の行く先を、先に開けておく球：頭の中心から前へ進んだ秒の所に置く。半径（頭の半幅に対する倍率）と強さ。
constexpr float kHeadOpenSeconds = 0.3f;
constexpr float kHeadOpenRadius = 3.5f;
constexpr float kHeadOpenStrength = 0.01f;
// 中の実体がある時に、こぶごとの球の大きさと濃さのむらへ掛ける割合（むらが大きいと、煙の体が途切れて玉の列になる）。
constexpr float kSolidLumpVary = 0.85f;
// 中の実体がある時の「小さいこぶ」：同じ所を通る点のうち、別の向きへ置く組の数。
constexpr int kKnotGroups = 3;
// 中の実体がある時に、下へ垂れる煙の速さへ掛ける倍率（体の下に長い幕を下げない。竜の輪郭を残す）。
constexpr float kSolidDrip = 0.25f;
// 中の実体がある時の、体の中の稲光：熱い煙を置く所の、背骨からの距離と、球の大きさへ掛ける倍率（どちらも煙の体の太さに
// 対して）。
constexpr float kSolidFlashOff = 0.5f;
constexpr float kSolidFlashSize = 0.6f;

constexpr int kFlashSlots = 3;
// 体のかすかな火：同時に入れる所の数、1 秒に入れ替わる回数、背骨からの距離と球の大きさ（どちらも煙の体の太さに対して）、
// 強さ（bodyEmber に掛ける）、昇る速さ (m/秒)。
constexpr int kEmberSlots = 6;
constexpr float kEmberRate = 3.0f;
constexpr float kEmberOff = 0.7f;
constexpr float kEmberSize = 0.35f;
constexpr float kEmberStrength = 20.0f;
constexpr float kEmberRise = 2.0f;
constexpr int kBreachPoints = 8;
// 注入の強さの上限（エンジンの上限は 10000）。
constexpr float kStrengthLimit = 4000.0f;
// 注入の球が 1 点を通り過ぎる間の、重み（中心から (1 − r/R)²）の平均。
constexpr float kFalloffMean = 1.0f / 3.0f;
// 頭が置く煙の強さを決める時の、速さの下限 (m/秒。止まりかけても煙が途切れないように)。
constexpr float kMinPassSpeed = 10.0f;
// 体に沿って並べる点の寄せ方（1 より大きいほど頭の近くに集まる）。
constexpr float kArcPower = 1.35f;
// 演出の太さと、煙の管の芯の太さを変える速さ（秒）。
constexpr float kRadiusSeconds = 1.2f;
// 入りの演出の太い体から、島の上の戦いの太さへ細らせる速さ（秒。速いと、外側の煙がまとめて剥がれて散る）。
constexpr float kArenaRadiusSeconds = 3.0f;
constexpr float kCoreSeconds = 0.5f;
// 体に付いて動く域：胴が速すぎる状態がこの秒より続いたら、域を消す（島の上の戦いは、突きの短い間では消さない）。
constexpr float kBodyFastSeconds = 0.25f;
constexpr float kArenaFastSeconds = 0.7f;
// 流体が煙を入れられない首（域の端から出た所）を煙の管で見せる：これより長く空いたら見せ始める (m)、出し入れの秒。
constexpr float kTubeGapMeters = 3.0f;
constexpr float kTubeSeconds = 0.25f;
constexpr float kTubeHoldSeconds = 0.8f;
// 見せている首の管を縮める速さ (m/秒。伸ばすのはすぐ)。
constexpr float kTubeShrinkSpeed = 15.0f;
// 体に付いて動く域の狙いの所（頭からの割合）を、ふだんの値と、頭がプレイヤーのそばへ来ている間の値の間で寄せる秒。
constexpr float kAnchorShareSeconds = 0.9f;
// 巻き付きで天へ伸びる・降りる間の、体に付いて動く域：狙いの所（頭からの割合）とそこへ寄せる秒、頭から上下に離れてよい
// 長さ（域の高さに対する割合）、狙いへ寄せる秒・先へ進める速さをならす秒（頭が速く縦に動くので、ふだんより早く追う）。
constexpr float kCoilAnchorShare = 0.17f;
constexpr float kCoilAnchorSeconds = 0.4f;
constexpr float kCoilHeadShare = 0.25f;
constexpr float kCoilFollowSeconds = 0.25f;
constexpr float kCoilLeadSeconds = 0.2f;
// 演出の動き（巻き付き・入りの終わりの構え）の間、胴の煙の量を速さに合わせる：この速さ (m/秒。外周を回る速さ) の時を 1 とし、上限はこの倍。煙の源は時間で
// 煙を入れるので、速く飛ぶほど 1 か所に置く煙が減り、頭のすぐ後ろの首が透けて、頭と体が離れて見える。
constexpr float kCoilSmokeSpeed = 18.0f;
constexpr float kCoilSmokeMax = 3.5f;
// 島の真ん中の動かない域を、使うまで退けておく深さ (m。島のずっと下)。
constexpr float kCoilParkMeters = 600.0f;
// 胴と尾の煙の源：前のフレームからこれより大きく跳んだ源は、出し直す（動かすと、エンジンが前の所からの線分を掃いて
// 煙を入れるので、跳んだ先まで煙の筋が引かれる）。頭の速さ × フレームの秒 × 倍率と、下限 (m)。
constexpr float kChunkJumpScale = 3.0f;
constexpr float kChunkJumpMeters = 8.0f;
// 点がこの速さ (m/秒) を超えると、エンジンは煙を通り道に沿って伸ばさず、子ステップごとに 1 つの球として置く（煙が
// 丸い玉の列になる）。頭が舞台の域を出た後の体は、kSweepFade (m/秒) 手前から煙を絞り、この速さで入れるのをやめる。
constexpr float kSweepSpeed = 60.0f;
constexpr float kSweepFade = 3.0f;

// 吸い込み：口へ引く力を置く数と、口の軸に沿った所・球の半径（どちらも、引く範囲の長さに対する割合）・強さの割合。
constexpr int kPullPoints = 3;
constexpr float kPullAlong[kPullPoints] = {0.22f, 0.5f, 0.82f};
constexpr float kPullRadius[kPullPoints] = {0.3f, 0.4f, 0.5f};
constexpr float kPullShare[kPullPoints] = {1.0f, 0.7f, 0.45f};
// …回す力を置く数、輪を置く所（引く範囲の長さに対する割合）、回す力に混ぜる内向きの割合（回した煙が外へ逃げない）。
constexpr int kSwirlPoints = 6;
constexpr float kSwirlAlong = 0.3f;
constexpr float kSwirlInward = 0.3f;
// …口の吸い込みの球が、中の煙を消す速さ (1/秒)。
constexpr float kSinkAbsorb = 3.0f;
// …煙の筋：体の上で出る所（体の長さに対する割合の幅）、体の面からの出方（体の太さに対する倍率）、進む速さの上限
// (m/秒。60 を超えると丸い玉になる)、口へ寄る形（軸に沿った長さ・半径・回りの指数）、口での太さ（倍率）、濃さの出入りの
// 指数、速さを測る刻み（秒）。
constexpr float kWispArcFrom = 0.08f;
constexpr float kWispArcTo = 0.92f;
constexpr float kWispSurface = 0.7f;
constexpr float kWispMaxSpeed = 54.0f;
constexpr float kWispAlongPower = 1.5f;
constexpr float kWispRadiusPower = 0.9f;
constexpr float kWispTurnPower = 1.2f;
constexpr float kWispThin = 0.45f;
constexpr float kWispFadePower = 0.6f;
constexpr float kWispProbeSeconds = 0.01f;
// …筋の道が、口に入るまでに内外へ揺れる回数。
constexpr float kWispWobbleTurns = 1.5f;
// …筋の濃淡：道の途中で濃さを変える幅（割合）と速さ（1 秒の回数。速すぎると、粒の列に見える）。
constexpr float kWispLumps = 0.55f;
constexpr float kWispLumpRate = 2.3f;
// …こらえている間の、口の吸い込み・引き・筋の煙の強さ（倍率）。
constexpr float kAbsorbHoldPower = 0.55f;
// …何本かに 1 本は、体からではなく口の前の輪から出る渦の筋にする。その巻く回数と、口に入るまでの秒（ふつうの筋に
// 対する倍率）。
constexpr int kVortexEvery = 3;
constexpr float kVortexTurns = 1.4f;
constexpr float kVortexLife = 0.55f;
// …これより短くなった体からは、筋を出し直さない (m)。
constexpr float kWispMinBody = 8.0f;

// 背骨の折れ線（頭の中心から尾へ）。
using Path = SerpentSpinePath;

struct PathSample {
    Vec3 position{};
    // 尾へ向かう向き（長さ 1）。
    Vec3 tangent{0.0f, 0.0f, -1.0f};
};

PathSample At(const Path& path, float arc, Vec3 fallbackTangent) {
    if (path.count < 2)
        return {path.points[0], fallbackTangent};
    arc = std::clamp(arc, 0.0f, path.total);
    size_t index = 1;
    while (index + 1 < path.count && path.arcs[index] < arc)
        ++index;
    const float span = std::max(path.arcs[index] - path.arcs[index - 1], 1.0e-4f);
    const float t = Clamp01((arc - path.arcs[index - 1]) / span);
    return {Lerp(path.points[index - 1], path.points[index], t),
            Normalize(Difference(path.points[index], path.points[index - 1]), fallbackTangent)};
}

// 軸 tangent に直角な 2 つの向き。
void Frame(Vec3 tangent, Vec3& normal, Vec3& binormal) {
    const Vec3 up = std::fabs(tangent.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
    normal = Normalize(Cross(tangent, up), Vec3{1.0f, 0.0f, 0.0f});
    binormal = Cross(tangent, normal);
}

bool InStage(const Serpent& rules, const SerpentLook& look, Vec3 world, float margin) {
    const Vec3 local = RotateY(Difference(world, rules.stageOrigin), -rules.stageYaw);
    return std::fabs(local.x - look.fluidStageCenter.x) < look.fluidStageSize.x * 0.5f - margin &&
           std::fabs(local.y - look.fluidStageCenter.y) < look.fluidStageSize.y * 0.5f - margin &&
           std::fabs(local.z - look.fluidStageCenter.z) < look.fluidStageSize.z * 0.5f - margin;
}

// 頭が通った道のりを fluidLumpLength ごとに刻んだ 1 つ分（こぶ）の、煙の置き方。
struct Lump {
    // 背骨のまわりの、煙を寄せる向き (rad)。
    float angle = 0.0f;
    // 背骨から離す距離・入れる球の大きさ・濃さ（どれも倍率）。
    float off = 1.0f;
    float size = 1.0f;
    float amount = 1.0f;
    uint32_t seed = 0u;
};

// cell 番めのこぶ。頭の後から来る点も、同じ所では同じこぶを使う（点ごとに変えると、塗り重なってむらが消え、丸い管に
// なる）。vary は濃さと大きさのむら、reach は離す距離のむら（どちらも 0〜1）。
Lump LumpAt(float cell, float vary, float reach) {
    Lump lump;
    lump.seed = SerpentHash::Mix(static_cast<uint32_t>(static_cast<int64_t>(std::floor(cell)) + 0x40000000), 77u);
    lump.angle = kTau * SerpentHash::Unit(SerpentHash::Mix(lump.seed, 1u));
    lump.off = Lerp(1.0f, Lerp(0.15f, 1.85f, SerpentHash::Unit(SerpentHash::Mix(lump.seed, 2u))), Clamp01(reach));
    lump.size = Lerp(1.0f, Lerp(0.6f, 1.2f, SerpentHash::Unit(SerpentHash::Mix(lump.seed, 3u))), Clamp01(vary));
    const float pick = SerpentHash::Unit(SerpentHash::Mix(lump.seed, 4u));
    const float amount =
        pick < kLumpGapShare ? kLumpGapAmount : Lerp(0.7f, 1.9f, (pick - kLumpGapShare) / (1.0f - kLumpGapShare));
    lump.amount = Lerp(1.0f, amount, Clamp01(vary));
    return lump;
}

struct Sender {
    HIKARI::WorldView& world;
    HIKARI::GameProjectObjectHandle owner;
    SerpentFluidState& fluid;
    int sent = 0;

    void Emit(uint64_t id, Vec3 position, float radius, float strength, Vec3 velocity, float heat,
              uint32_t channels = FluidChannels::kSerpentBody) {
        if (strength <= 0.0f || radius <= 0.0f)
            return;
        HIKARI::GameProjectFluidInteraction emit{};
        emit.kind = HIKARI::GameProjectFluidInteractionKind::Emit;
        emit.position = position;
        emit.extents = {std::max(radius, 0.01f), std::max(heat, 0.0f), 0.0f};
        emit.direction = velocity;
        emit.strength = std::min(strength, kStrengthLimit);
        emit.channels = channels;
        FluidSubmit::Send(world, owner, id, emit, fluid.accepted);
        ++sent;
    }

    // 燃料（域の燃焼が、炎と煤の煙にする）。heat は入れる時の温度（域の燃え始める温度より上なら、すぐ燃える）。
    void Fuel(uint64_t id, Vec3 position, float radius, float strength, Vec3 velocity, float heat, uint32_t channels) {
        if (strength <= 0.0f || radius <= 0.0f)
            return;
        HIKARI::GameProjectFluidInteraction fuel{};
        fuel.kind = HIKARI::GameProjectFluidInteractionKind::Fuel;
        fuel.position = position;
        fuel.extents = {std::max(radius, 0.01f), std::max(heat, 0.0f), 0.0f};
        fuel.direction = velocity;
        fuel.strength = std::min(strength, kStrengthLimit);
        fuel.channels = channels;
        FluidSubmit::Send(world, owner, id, fuel, fluid.accepted);
        ++sent;
    }

    // 一度きりの押し：direction（長さ 1）へ speed (m/秒)。direction が 0 なら、中心から外へ広がる。
    void Burst(uint64_t id, Vec3 position, float radius, float speed, Vec3 direction = {},
               uint32_t channels = FluidChannels::kSerpentBody) {
        if (speed <= 0.0f || radius <= 0.0f)
            return;
        FluidSubmit::Send(world, owner, id,
                          FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Impulse, position, radius,
                                            direction, speed, channels),
                          fluid.accepted);
        ++sent;
    }
};

void StopOne(HIKARI::WorldView& world, HIKARI::GameProjectVfxPlaybackHandle& handle) {
    if (handle.IsValid())
        world.GetVfx().Stop(handle);
    handle = {};
}

// 頭の煙（頭のモデルの輪郭に煙を満たす、頭に付いて動く細かい域）を出す・置き直す。amount は頭を包む煙の量の倍率、
// eyes は目の熱い煙の量の倍率（隙の間に包む煙を薄くしても、目は暗くしない）、fire は頭の輪郭に沿って燃える燃料の量の
// 倍率（資産の Head Fire の源）、spread はその火が頭の後ろから前へ広がっている割合（0〜1。1 で顔まで燃える）。
void PlaceHead(HIKARI::WorldView& world, const SerpentState& serpent, SerpentLook& look, float radius, float amount,
               float eyes, float fire, float spread) {
    HIKARI::GameProjectVfxPlaybackHandle& handle = look.state.fluid.headVfx;
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, "input.amount", amount);
    VfxParameters::SetFloat(parameters, "input.eyes", eyes);
    VfxParameters::SetFloat(parameters, "input.fire", fire);
    VfxParameters::SetFloat(parameters, "input.spread", spread);
    const bool playing = handle.IsValid();
    if (!VfxPlayback::PlayOrUpdate(world, handle, look.coreHeadSmokeEffect,
                                   SerpentBodyModels::HeadTransform(serpent, look, radius), parameters) &&
        playing)
        handle = {};
}

void StopChunks(HIKARI::WorldView& world, SerpentFluidState& fluid, int from) {
    for (int index = std::max(from, 0); index < kSerpentChunkCapacity; ++index)
        StopOne(world, fluid.chunkVfx[index]);
}

// 続く域を出す・置き直す。受け付けられなくなった再生は手放す（次のフレームに出し直す）。
void Place(HIKARI::WorldView& world, HIKARI::GameProjectVfxPlaybackHandle& handle, const HIKARI::VfxAsset& asset,
           Vec3 position, Quat rotation) {
    HIKARI::GameProjectTransform transform{};
    transform.position = position;
    transform.rotation = rotation;
    transform.scale = {1.0f, 1.0f, 1.0f};
    const HIKARI::GameProjectVfxParameterOverrides parameters{};
    const bool playing = handle.IsValid();
    if (!VfxPlayback::PlayOrUpdate(world, handle, asset, transform, parameters) && playing)
        handle = {};
}

// 長さを limit までに抑えた vector。
Vec3 Limited(Vec3 vector, float limit) {
    const float length = Length(vector);
    return length > limit ? Scale(vector, limit / length) : vector;
}

// 体に付いて動く域を、頭から length × fluidBodyAnchorShare (m) 後ろの背骨の点へ寄せる（length は、煙の体の長さ m）。
// 尾の後ろに残る煙の余地を、頭の前より広く取る（頭には頭の域がある）。体を囲む箱の真ん中は追わない：頭が向きを変える
// たびに箱の端が入れ替わって狙いが跳ね、エンジンは域の動きを 0.1 秒遅れでしか打ち消さないので、域の中の煙がぜんぶ
// 一緒に滑る。域は回さない（回すと、中の煙が域と一緒に振り回される）。
// vertical は、巻き付きで天へ伸びる・天から降りる間：狙いの高さを頭から離しすぎず、早く追う（域は平たいので、体の真ん中に
// 置くと、首から先が域の上下へ出て、頭と体が離れて見える）。
void PlaceBody(HIKARI::WorldView& world, const Path& path, float length, SerpentLook& look, Vec3 head, bool vertical,
               float dt) {
    const float follow = vertical ? kCoilFollowSeconds : look.fluidBodyFollowSeconds;
    const float lead = vertical ? kCoilLeadSeconds : look.fluidBodyLeadSeconds;
    SerpentFluidState& fluid = look.state.fluid;
    // 狙いは、背骨の 1 点ではなく、fluidBodyAnchorWindow の長さにわたる平均（体を伝う波で域が左右へ振られない）。
    const float anchor = length * Clamp01(fluid.anchorShare);
    const float window = std::min(std::max(look.fluidBodyAnchorWindow, 0.0f), 2.0f * std::min(anchor, path.total - anchor));
    Vec3 target{};
    for (int k = 0; k < kAnchorSamples; ++k)
        target = Add(target, path.Smooth(anchor + window * ((static_cast<float>(k) + 0.5f) / kAnchorSamples - 0.5f)));
    target = Scale(target, 1.0f / static_cast<float>(kAnchorSamples));
    if (vertical) {
        const float within = look.fluidBodySize.y * kCoilHeadShare;
        target.y = std::clamp(target.y, head.y - within, head.y + within);
    }
    if (fluid.bodyPlaced && Length(Difference(target, fluid.bodyCenter)) > look.fluidBodyRestartMeters) {
        // 煙の入った域は、一気に動かさない（中の煙がまるごと付いて来る）。域を消して、空の域を狙いの所へ出し直す。
        GameLog::InfoBounded<200>("Serpent", "FluidBodyRestart gap=%.1f target=(%.1f,%.1f,%.1f)",
                                  static_cast<double>(Length(Difference(target, fluid.bodyCenter))),
                                  static_cast<double>(target.x), static_cast<double>(target.y),
                                  static_cast<double>(target.z));
        StopOne(world, fluid.bodyVfx);
        fluid.bodyPlaced = false;
    }
    if (!fluid.bodyPlaced) {
        fluid.bodyCenter = target;
        fluid.bodyVelocity = {};
        fluid.bodyPlaced = true;
        fluid.bodyAgeSeconds = 0.0f;
        GameLog::InfoBounded<160>("Serpent", "FluidBodyPlace target=(%.1f,%.1f,%.1f)", static_cast<double>(target.x),
                                  static_cast<double>(target.y), static_cast<double>(target.z));
    } else if (dt > 1.0e-5f) {
        // 狙いが進む速さをならして先に進めてから、ずれを縮める（規則の tick と描画のフレームの数が違っても、域が
        // なめらかに動く。エンジンは域の動きから、煙を置いて行く風を見積もる）。域が動ける速さより速い狙いの動き
        // （背骨が置き直された時）は、その速さまでしか数えない。
        const float maxSpeed = std::max(look.fluidBodyMaxSpeed, 0.0f);
        const Vec3 measured = Limited(Scale(Difference(target, fluid.bodyTarget), 1.0f / dt), maxSpeed);
        // 狙いの進む速さは fluidBodyLeadSeconds でならす（規則の tick と描画のフレームの数が違うので、フレームごとの
        // 速さは 1 tick 分と 2 tick 分を行き来する）。
        fluid.bodyVelocity = Lerp(fluid.bodyVelocity, measured, ExpFollow(dt, std::max(0.01f, lead)));
        const Vec3 wanted = Lerp(Add(fluid.bodyCenter, Scale(fluid.bodyVelocity, dt)), target, ExpFollow(dt, follow));
        // 1 フレームに動かす距離を抑える（速く動かした分だけ、中の煙が域と一緒に滑る）。
        fluid.bodyCenter = Add(fluid.bodyCenter, Limited(Difference(wanted, fluid.bodyCenter), maxSpeed * dt));
    }
    fluid.bodyTarget = target;
    fluid.bodyAgeSeconds += std::max(dt, 0.0f);
    Place(world, fluid.bodyVfx, look.fluidBodyEffect, fluid.bodyCenter, Quat{0.0f, 0.0f, 0.0f, 1.0f});
}

// 巻き付きの、島の真ん中の動かない域の中で、その点に煙を入れてよい割合。端の吸い込みの殻が無いので、箱の面の手前
// fluidCoilEdgeFade で絞るだけ。
float InsideStill(const SerpentLook& look, Vec3 world) {
    const Vec3 local = Difference(world, look.state.fluid.coilCenter);
    const float room = std::min(
        look.fluidCoilSize.x * 0.5f - std::fabs(local.x),
        std::min(look.fluidCoilSize.y * 0.5f - std::fabs(local.y), look.fluidCoilSize.z * 0.5f - std::fabs(local.z)));
    return Smoothstep(room / std::max(look.fluidCoilEdgeFade, 0.5f));
}

// 体に付いて動く域の中で、その点に煙を入れてよい割合。域の端には、煙を吸って消す丸い殻（資産の Edge Absorb）が
// あるので、その内側の丸い境（域の中心から面までを 1 として fluidBodyEmitShare）の手前 fluidEdgeFade (m) で 0 へ絞る。
float InsideBody(const SerpentLook& look, Vec3 world) {
    // 巻き付いた後は、島の真ん中の動かない域だけを使う。
    if (look.state.fluid.coilActive)
        return InsideStill(look, world);
    const Vec3 local = Difference(world, look.state.fluid.bodyCenter);
    const float share = Length(Vec3{local.x / std::max(look.fluidBodySize.x * 0.5f, 0.01f),
                                    local.y / std::max(look.fluidBodySize.y * 0.5f, 0.01f),
                                    local.z / std::max(look.fluidBodySize.z * 0.5f, 0.01f)});
    if (share < 1.0e-4f)
        return 1.0f;
    // その向きに、境までの残りの長さ (m)。
    const float room = (look.fluidBodyEmitShare - share) * Length(local) / share;
    return Smoothstep(room / std::max(look.fluidEdgeFade, 0.5f));
}

// 世界の軸にそろえた箱（中心 center・大きさ size）の中か。
bool InBox(Vec3 center, HIKARI::Vec3 size, Vec3 point) {
    const Vec3 local = Difference(point, center);
    return std::fabs(local.x) < size.x * 0.5f && std::fabs(local.y) < size.y * 0.5f &&
           std::fabs(local.z) < size.z * 0.5f;
}

// 輪の下の地面の高さ（規則が測った角度の間を補う。測っていなければ島の真ん中の高さ）。
float WallGround(const SerpentState& serpent, float angle) {
    if (!serpent.wallGroundKnown)
        return serpent.wallCenter.y;
    const float turns = angle / kTau;
    const float u = (turns - std::floor(turns)) * static_cast<float>(kSerpentWallSamples);
    const size_t a = static_cast<size_t>(u) % kSerpentWallSamples;
    const size_t b = (a + 1u) % kSerpentWallSamples;
    return Lerp(serpent.wallGround[a], serpent.wallGround[b], u - std::floor(u));
}

// 巻き付いた輪の壁の煙（壁だけの域へ入れる）：叩きつけた所から、輪に沿って割れ目が両側へ走り（壁が立ち上がる間に
// 半周ずつ。反対側で出会う）、通った所の割れ目から煙が滲み出て昇る。源は輪の上を滑って回り（隣どうし逆向き）、通った
// 割れ目に煙を置いて行く（止まった源は丸い玉になる）。いくつかの源は、地面すれすれに熱い細い煙も入れて、割れ目の奥を
// 光らせる。
void EmitWall(Sender& sender, const SerpentState& serpent, const SerpentLook& look, float dt) {
    SerpentFluidState& fluid = sender.fluid;
    const float rise = Clamp01(serpent.wallRise);
    if (rise <= 0.0f || serpent.wallRadius <= 1.0f) {
        fluid.wallSeconds = 0.0f;
        fluid.wallFront = 0.0f;
        return;
    }
    const float radius = serpent.wallRadius;
    const Vec3 center = serpent.wallCenter;
    if (fluid.wallSeconds <= 0.0f) {
        // 立ち始め：叩きつけた頭のいる所から割れ目が走る。
        fluid.wallStartAngle = std::atan2(serpent.headPosition.z - center.z, serpent.headPosition.x - center.x);
        fluid.wallFront = 0.0f;
    }
    fluid.wallSeconds += dt;
    constexpr uint32_t channel = FluidChannels::kSerpentWall;
    // 輪の内側へ漂って来た壁の煙を消す（島の上に薄い煙が広がると、描画が重なった域を細かく歩き続ける）。域の中心から
    // 輪の外 fluidWallDrainEdge まで届き、中心から二乗で弱まるので、輪の上の壁はほとんど削らない。
    if (look.fluidWallDrain > 0.0f) {
        HIKARI::GameProjectFluidInteraction drain =
            FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force,
                              Vec3{center.x, center.y + look.fluidWallHeight, center.z},
                              std::max(radius + look.fluidWallDrainEdge, 1.0f), Vec3{}, 0.0f, channel);
        drain.absorption = std::min(look.fluidWallDrain, 1000.0f);
        FluidSubmit::Send(sender.world, sender.owner, kWallDrainId, drain, fluid.accepted);
        ++sender.sent;
    }
    const auto ring = [&](float angle, float out, float lift) {
        return Vec3{center.x + std::cos(angle) * out, WallGround(serpent, angle) + lift,
                    center.z + std::sin(angle) * out};
    };
    // 割れ目の先（叩きつけた所から片側へ、半周に対する割合）と、このフレームに進んだ速さ (m/秒)。
    const float front = rise;
    const float runSpeed = dt > 0.0f ? radius * kPi * std::max(front - fluid.wallFront, 0.0f) / dt : 0.0f;
    fluid.wallFront = front;
    const int runners = std::clamp(look.fluidWallRunners, 0, kWallRunLimit);
    if (front < 1.0f && runners > 0 && look.fluidWallRunDensity > 0.0f) {
        const float r = std::max(look.fluidWallRunRadius, 0.3f);
        const float up = std::max(look.fluidWallRunRise, 0.0f);
        const float strength =
            look.fluidWallRunDensity * std::max(runSpeed, kMinPassSpeed) / (2.0f * r * kFalloffMean);
        for (int side = 0; side < 2; ++side) {
            const float dir = side == 0 ? 1.0f : -1.0f;
            const float angle = fluid.wallStartAngle + dir * kPi * front;
            const Vec3 out{std::cos(angle), 0.0f, std::sin(angle)};
            for (int k = 0; k < runners; ++k) {
                const float offset = runners > 1 ? look.fluidWallRunSpread *
                                                       (static_cast<float>(k) / static_cast<float>(runners - 1) - 0.5f) * 2.0f
                                                 : 0.0f;
                sender.Emit(kWallRunBase + static_cast<uint64_t>(side * kWallRunLimit + k),
                            ring(angle, radius + offset, r * 0.5f), r, strength,
                            Add(Vec3{0.0f, up, 0.0f}, Scale(out, up * 0.3f)), look.fluidWallHeat * 2.0f, channel);
            }
        }
    }
    // 割れ目がまだ通っていない所では、源の煙を出さない（叩きつけた所からの角度で決める）。
    const auto opened = [&](float angle) {
        if (front >= 1.0f)
            return 1.0f;
        float off = std::fmod(angle - fluid.wallStartAngle + kPi, kTau);
        if (off < 0.0f)
            off += kTau;
        off = std::fabs(off - kPi);
        return Smoothstep((kPi * front - off) / kWallRunEdge);
    };
    const int seeps = std::clamp(look.fluidWallSeeps, 0, kWallSeepLimit);
    if (seeps == 0)
        return;
    const float slide = std::max(look.fluidWallSlideSpeed, 0.5f);
    fluid.wallTurn = std::fmod(fluid.wallTurn + slide / radius * dt, kTau);
    const float pace = std::max(slide, kMinPassSpeed);
    const float share = Clamp01(look.fluidWallGlowShare);
    const float glowRadius = std::max(look.fluidWallGlowRadius, 0.05f);
    for (int k = 0; k < seeps; ++k) {
        const float dir = (k % 2 == 0) ? 1.0f : -1.0f;
        const float angle = kTau * static_cast<float>(k) / static_cast<float>(seeps) + dir * fluid.wallTurn;
        const float vary = SerpentHash::Unit(SerpentHash::Mix(0x5eedu, static_cast<uint32_t>(k)));
        const float wander = look.fluidWallWander *
                             std::sin(fluid.wallSeconds * (0.6f + 0.5f * vary) + kTau * vary);
        const float seep = std::max(look.fluidWallSeepRadius, 0.1f) * Lerp(0.8f, 1.2f, vary);
        const float open = opened(angle);
        sender.Emit(kWallBase + static_cast<uint64_t>(k), ring(angle, radius + wander, kWallSeepLift), seep,
                    look.fluidWallDensity * pace / (2.0f * seep * kFalloffMean) * open,
                    Vec3{0.0f, std::max(look.fluidWallRiseSpeed, 0.0f), 0.0f}, look.fluidWallHeat, channel);
        // 割れ目の光：share の割合の源だけ（0.5 なら 1 つおき）。
        if (share > 0.0f && std::fmod(static_cast<float>(k) * share, 1.0f) + share >= 1.0f - 1.0e-4f)
            sender.Emit(kWallGlowBase + static_cast<uint64_t>(k), ring(angle, radius + wander, kWallGlowLift),
                        glowRadius, look.fluidWallGlowDensity * pace / (2.0f * glowRadius * kFalloffMean) * open,
                        Vec3{0.0f, 0.5f, 0.0f}, look.fluidWallGlowHeat, channel);
    }
}

// 吸い込みの間の域と、口で煙を食べる源を出す・置き直す。大蛇が入りきった後も fluidAbsorbLingerSeconds の間は残し、
// 資産の「残りを消す」入力を入れる。出ていれば true。
bool PlaceAbsorb(HIKARI::WorldView& world, const SerpentState* serpent, SerpentLook& look, float dt) {
    SerpentFluidState& fluid = look.state.fluid;
    const bool absorbing = look.fluidEnabled && look.lookEnabled && look.fluidAbsorbEffect.IsSet() &&
                           serpent != nullptr && serpent->mode != SerpentMode::Hidden && serpent->absorbOpen;
    const bool inside = absorbing && serpent->presence > 0.0f;
    if (inside) {
        fluid.absorbIdleSeconds = 0.0f;
        fluid.absorbMouth = serpent->absorbMouth;
        fluid.absorbAxis = Normalize(serpent->absorbAxis, Vec3{0.0f, 0.0f, 1.0f});
        fluid.absorbCenter = serpent->absorbCenter;
    } else {
        fluid.absorbIdleSeconds += dt;
    }
    // 気流の筋：吸い込まれている間だけ。引きの強さで量を変える。
    if (inside && serpent->mode == SerpentMode::Absorbed && look.fluidAbsorbStreakEffect.IsSet()) {
        HIKARI::GameProjectTransform at{};
        at.position = fluid.absorbMouth;
        at.rotation = RotationFromYAxis(fluid.absorbAxis);
        at.scale = {1.0f, 1.0f, 1.0f};
        HIKARI::GameProjectVfxParameterOverrides power{};
        VfxParameters::SetFloat(
            power, "input.power",
            Lerp(look.fluidAbsorbStreakHold, look.fluidAbsorbStreakSurge, Clamp01(serpent->absorbSurge)));
        // 引きが始まった所で、遠くから口へ一斉に飛び込む筋（FinalShowShape が数え始める）。
        const float implode = look.state.absorbImplodeTimer;
        VfxParameters::SetFloat(
            power, "input.implode",
            implode >= 0.0f && implode < look.fluidAbsorbImplodeSeconds ? look.fluidAbsorbImplodeAmount : 0.0f);
        const bool streakPlaying = fluid.absorbStreakVfx.IsValid();
        if (!VfxPlayback::PlayOrUpdate(world, fluid.absorbStreakVfx, look.fluidAbsorbStreakEffect, at, power) &&
            streakPlaying)
            fluid.absorbStreakVfx = {};
    } else {
        StopOne(world, fluid.absorbStreakVfx);
    }
    if (!absorbing || fluid.absorbIdleSeconds >= look.fluidAbsorbLingerSeconds) {
        StopOne(world, fluid.absorbVfx);
        StopOne(world, fluid.absorbMouthVfx);
        for (SerpentAbsorbWisp& wisp : fluid.wisps)
            wisp.life = 0.0f;
        return false;
    }
    HIKARI::GameProjectTransform transform{};
    transform.position = fluid.absorbCenter;
    transform.rotation = Quat{0.0f, 0.0f, 0.0f, 1.0f};
    transform.scale = {1.0f, 1.0f, 1.0f};
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetBool(parameters, "input.clear", !inside);
    const bool playing = fluid.absorbVfx.IsValid();
    if (!VfxPlayback::PlayOrUpdate(world, fluid.absorbVfx, look.fluidAbsorbEffect, transform, parameters) && playing)
        fluid.absorbVfx = {};
    if (look.fluidAbsorbMouthEffect.IsSet()) {
        HIKARI::GameProjectTransform mouth{};
        mouth.position = fluid.absorbMouth;
        mouth.rotation = RotationFromYAxis(fluid.absorbAxis);
        const float scale = std::max(look.fluidAbsorbMouthScale, 0.01f);
        mouth.scale = {scale, scale, scale};
        const bool mouthPlaying = fluid.absorbMouthVfx.IsValid();
        const HIKARI::GameProjectVfxParameterOverrides none{};
        if (!VfxPlayback::PlayOrUpdate(world, fluid.absorbMouthVfx, look.fluidAbsorbMouthEffect, mouth, none) &&
            mouthPlaying)
            fluid.absorbMouthVfx = {};
    }
    return fluid.absorbVfx.IsValid();
}

// 筋が出てから age 秒の時の位置：出た所から、口の軸の回りを巻きながら口へ寄る。
Vec3 WispAt(const SerpentFluidState& fluid, const SerpentAbsorbWisp& wisp, float age) {
    const float s = Clamp01(age / std::max(wisp.life, 0.01f));
    const float along = wisp.along * std::pow(1.0f - s, kWispAlongPower);
    // 道を、出た所と口では揺らさず、間で内外へ揺らす（なめらかな弧が何本も並ぶと、骨のように見える）。
    const float radius =
        wisp.radius * std::pow(1.0f - s, kWispRadiusPower) *
        (1.0f + fluid.wispWobble * std::sin(kPi * s) * std::sin(kWispWobbleTurns * kTau * s + wisp.wobble));
    // 口へ流れ込む向きの回り（体が渦の道を滑る向きと同じ）。
    const float angle = -kTau * wisp.turns * std::pow(s, kWispTurnPower);
    return Add(Add(fluid.absorbMouth, Scale(fluid.absorbAxis, along)),
               Add(Scale(wisp.e1, radius * std::cos(angle)), Scale(wisp.e2, radius * std::sin(angle))));
}

// 吸い込みの流れ：口が空気を吸い込み、口の前の煙を口へ引いて、軸の回りに回す。体の面からは、煙の筋が巻きながら口へ
// 飛ぶ。path は今の体（無ければ nullptr：飛んでいる筋は口まで進め、出し直さない）。
void EmitAbsorb(Sender& sender, const SerpentLook& look, const Path* path, float bodyLength, float radius, float surge,
                float dt) {
    SerpentFluidState& fluid = sender.fluid;
    fluid.wispWobble = Clamp01(look.fluidAbsorbWispWobble);
    // 一気に引かれている間は、口の吸い込み・引き・筋の煙を強める（こらえている間は弱める）。
    const float power = Lerp(kAbsorbHoldPower, std::max(look.fluidAbsorbSurgePower, 1.0f), Clamp01(surge));
    const Vec3 mouth = fluid.absorbMouth;
    const Vec3 axis = fluid.absorbAxis;
    const auto send = [&](uint64_t id, const HIKARI::GameProjectFluidInteraction& interaction) {
        FluidSubmit::Send(sender.world, sender.owner, id, interaction, fluid.accepted);
        ++sender.sent;
    };
    if (look.fluidAbsorbSinkSpeed > 0.0f) {
        HIKARI::GameProjectFluidInteraction sink = FluidSubmit::Push(
            HIKARI::GameProjectFluidInteractionKind::Force, mouth, std::max(look.fluidAbsorbSinkRadius, 0.5f), Vec3{},
            -look.fluidAbsorbSinkSpeed * power, FluidChannels::kSerpentBody);
        sink.absorption = kSinkAbsorb;
        send(kSinkId, sink);
    }
    const float reach = std::max(look.fluidAbsorbPullReach, 2.0f);
    if (look.fluidAbsorbPull > 0.0f) {
        for (int k = 0; k < kPullPoints; ++k)
            send(kPullBase + static_cast<uint64_t>(k),
                 FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force,
                                   Add(mouth, Scale(axis, reach * kPullAlong[k])), reach * kPullRadius[k],
                                   Scale(axis, -1.0f), look.fluidAbsorbPull * power * kPullShare[k],
                                   FluidChannels::kSerpentBody));
    }
    if (look.fluidAbsorbSwirl > 0.0f) {
        Vec3 normal{}, binormal{};
        Frame(axis, normal, binormal);
        const float ring = std::max(look.fluidAbsorbSwirlRadius, 1.0f);
        for (int k = 0; k < kSwirlPoints; ++k) {
            const float angle = kTau * static_cast<float>(k) / static_cast<float>(kSwirlPoints);
            const Vec3 out = Add(Scale(normal, std::cos(angle)), Scale(binormal, std::sin(angle)));
            const Vec3 around = Normalize(Difference(Scale(Cross(axis, out), -1.0f), Scale(out, kSwirlInward)), out);
            send(kSwirlBase + static_cast<uint64_t>(k),
                 FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force,
                                   Add(Add(mouth, Scale(axis, reach * kSwirlAlong)), Scale(out, ring)), ring * 1.1f,
                                   around, look.fluidAbsorbSwirl, FluidChannels::kSerpentBody));
        }
    }

    const int count = std::clamp(look.fluidAbsorbWisps, 0, kSerpentWispCapacity);
    for (int k = 0; k < kSerpentWispCapacity; ++k) {
        SerpentAbsorbWisp& wisp = fluid.wisps[k];
        if (k >= count) {
            wisp.life = 0.0f;
            continue;
        }
        if (wisp.life <= 0.0f && wisp.wait <= 0.0f && wisp.serial == 0u) {
            // 始めは、筋ごとにずらして出す（同時に出ると、同じ長さの弧が並ぶ）。
            wisp.wait =
                look.fluidAbsorbWispSeconds * static_cast<float>(k) / static_cast<float>(std::max(count, 1)) + 0.02f;
        }
        if (wisp.wait > 0.0f) {
            wisp.wait -= dt;
            if (wisp.wait > 0.0f)
                continue;
        }
        wisp.age += dt;
        if (wisp.life <= 0.0f || wisp.age >= wisp.life) {
            if (path == nullptr || bodyLength < kWispMinBody) {
                wisp.life = 0.0f;
                continue;
            }
            // 体の面の 1 点から出し直す。出る所・口に入るまでの秒・巻く回数・太さを、筋ごと・回ごとに変える。
            const uint32_t seed = SerpentHash::Mix(++wisp.serial, static_cast<uint32_t>(k) * 977u + 13u);
            wisp.size = Lerp(0.6f, 1.4f, SerpentHash::Unit(SerpentHash::Mix(seed, 5u)));
            wisp.wobble = kTau * SerpentHash::Unit(SerpentHash::Mix(seed, 6u));
            wisp.amount = Lerp(0.5f, 1.3f, SerpentHash::Unit(SerpentHash::Mix(seed, 7u)));
            Vec3 from{};
            const bool vortex = k % kVortexEvery == 0;
            if (vortex) {
                // 口の前の渦：口のすぐ前の輪から出て、速く何度も巻いて口へ入る（口の前に、回る煙の錐ができる）。
                Vec3 normal{}, binormal{};
                Frame(axis, normal, binormal);
                const float angle = kTau * SerpentHash::Unit(SerpentHash::Mix(seed, 8u));
                const float ring = std::max(look.fluidAbsorbSwirlRadius, 1.0f) *
                                   Lerp(0.6f, 1.1f, SerpentHash::Unit(SerpentHash::Mix(seed, 9u)));
                from =
                    Add(Add(mouth, Scale(axis, ring * Lerp(1.3f, 2.2f, SerpentHash::Unit(SerpentHash::Mix(seed, 1u))))),
                        Scale(Add(Scale(normal, std::cos(angle)), Scale(binormal, std::sin(angle))), ring));
            } else {
                // 出る所は、体のうち口の側（尾の先から fluidAbsorbWispReach まで）。
                const float span = std::min(bodyLength, std::max(look.fluidAbsorbWispReach, 5.0f));
                const float arc =
                    bodyLength - span * Lerp(kWispArcFrom, kWispArcTo, SerpentHash::Unit(SerpentHash::Mix(seed, 1u)));
                from = Add(path->Smooth(arc),
                           Scale(SerpentHash::Direction(SerpentHash::Mix(seed, 2u)), radius * kWispSurface));
            }
            const Vec3 offset = Difference(from, mouth);
            wisp.along = std::max(Dot(offset, axis), 2.0f);
            const Vec3 radial = Difference(offset, Scale(axis, Dot(offset, axis)));
            wisp.radius = std::max(Length(radial), 1.0f);
            Vec3 normal{}, binormal{};
            Frame(axis, normal, binormal);
            wisp.e1 = Normalize(radial, normal);
            wisp.e2 = Cross(axis, wisp.e1);
            wisp.turns = look.fluidAbsorbWispTurns * (vortex ? kVortexTurns : 1.0f) *
                         Lerp(0.7f, 1.3f, SerpentHash::Unit(SerpentHash::Mix(seed, 3u)));
            // 道のりのおおよその長さから、速すぎない秒にする。
            const float winding = kTau * wisp.turns * wisp.radius * 0.6f;
            const float length = std::sqrt(wisp.along * wisp.along + winding * winding);
            wisp.life = std::max(look.fluidAbsorbWispSeconds * (vortex ? kVortexLife : 1.0f) *
                                     Lerp(0.75f, 1.25f, SerpentHash::Unit(SerpentHash::Mix(seed, 4u))),
                                 length / kWispMaxSpeed);
            wisp.age = 0.0f;
        }
        const float s = Clamp01(wisp.age / wisp.life);
        const Vec3 at = WispAt(fluid, wisp, wisp.age);
        const Vec3 velocity = Scale(Difference(WispAt(fluid, wisp, wisp.age + kWispProbeSeconds), at),
                                    Clamp01(look.fluidAbsorbWispCarry) / kWispProbeSeconds);
        sender.Emit(kWispBase + static_cast<uint64_t>(k), at,
                    std::max(look.fluidAbsorbWispRadius, 0.1f) * wisp.size * Lerp(1.0f, kWispThin, s),
                    look.fluidAbsorbWispStrength * power * wisp.amount * std::pow(std::sin(kPi * s), kWispFadePower) *
                        (1.0f + kWispLumps * std::sin(kWispLumpRate * kTau * wisp.age + wisp.wobble * 3.0f)),
                    Add(velocity, kStill), 0.0f);
    }
}

// 島の上の戦いの逆吸い：大蛇の口へ吸い込まれる気流の筋（締めの演出と同じエフェクトを口に置く）と、口の前の地の霧・
// 輪の壁の煙を口へ引く力、口で霧を吸い込んで消す力。体の煙の域へは送らない（頭の煙が崩れない）。
void EmitInhale(HIKARI::WorldView& world, Sender& sender, const SerpentState& serpent, const SerpentLook& look) {
    SerpentFluidState& fluid = sender.fluid;
    const float inhale = serpent.mode == SerpentMode::Arena ? Clamp01(serpent.inhale) : 0.0f;
    if (inhale <= 0.0f) {
        StopOne(world, fluid.inhaleStreakVfx);
        StopOne(world, fluid.inhaleFlowVfx);
        return;
    }
    const Vec3 mouth = serpent.inhaleMouth;
    const Vec3 axis = Normalize(serpent.inhaleAxis, Vec3{0.0f, 0.0f, 1.0f});
    // 地面に沿って口へ流れ込む土ぼこりと火の粉：口に置き、局所の +Z を、吸い込まれる側の地面の点へ向ける（粒は、その
    // 面の上を口へ向かって流れる）。
    const bool flow = look.inhaleFlowEffect.IsSet();
    if (flow) {
        const Vec3 flat = Normalize(Vec3{axis.x, 0.0f, axis.z}, Vec3{0.0f, 0.0f, 1.0f});
        const Vec3 ahead = Add(mouth, Scale(flat, std::max(look.inhaleFlowReach, 4.0f)));
        const Vec3 forward =
            Normalize(Difference(Vec3{ahead.x, serpent.inhaleFloor + kInhaleFlowLift, ahead.z}, mouth), flat);
        const Vec3 right = Normalize(Cross(Vec3{0.0f, 1.0f, 0.0f}, forward), Vec3{1.0f, 0.0f, 0.0f});
        HIKARI::GameProjectTransform at{};
        at.position = mouth;
        at.rotation = RotationFromAxes(right, Cross(forward, right), forward);
        at.scale = {1.0f, 1.0f, 1.0f};
        HIKARI::GameProjectVfxParameterOverrides power{};
        VfxParameters::SetFloat(power, "input.power", inhale);
        const bool playing = fluid.inhaleFlowVfx.IsValid();
        if (!VfxPlayback::PlayOrUpdate(world, fluid.inhaleFlowVfx, look.inhaleFlowEffect, at, power) && playing)
            fluid.inhaleFlowVfx = {};
    } else {
        StopOne(world, fluid.inhaleFlowVfx);
    }
    if (!flow && look.fluidAbsorbStreakEffect.IsSet() && look.fluidInhaleStreakPower > 0.0f) {
        HIKARI::GameProjectTransform at{};
        at.position = mouth;
        at.rotation = RotationFromYAxis(axis);
        at.scale = {1.0f, 1.0f, 1.0f};
        HIKARI::GameProjectVfxParameterOverrides power{};
        VfxParameters::SetFloat(power, "input.power", look.fluidInhaleStreakPower * inhale);
        VfxParameters::SetFloat(power, "input.implode", 0.0f);
        const bool playing = fluid.inhaleStreakVfx.IsValid();
        if (!VfxPlayback::PlayOrUpdate(world, fluid.inhaleStreakVfx, look.fluidAbsorbStreakEffect, at, power) &&
            playing)
            fluid.inhaleStreakVfx = {};
    } else {
        StopOne(world, fluid.inhaleStreakVfx);
    }
    constexpr uint32_t channels = FluidChannels::kFog | FluidChannels::kSerpentWall | FluidChannels::kSerpentMist;
    const auto send = [&](uint64_t id, const HIKARI::GameProjectFluidInteraction& interaction) {
        FluidSubmit::Send(sender.world, sender.owner, id, interaction, fluid.accepted);
        ++sender.sent;
    };
    if (look.fluidInhaleSinkSpeed > 0.0f) {
        HIKARI::GameProjectFluidInteraction sink =
            FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force, mouth,
                              std::max(look.fluidInhaleSinkRadius, 0.5f), Vec3{}, -look.fluidInhaleSinkSpeed * inhale,
                              channels);
        sink.absorption = kSinkAbsorb;
        send(kInhaleSinkId, sink);
    }
    if (look.fluidInhalePull > 0.0f) {
        const float reach = std::max(look.fluidInhalePullReach, 2.0f);
        for (int k = 0; k < kPullPoints; ++k)
            send(kInhalePullBase + static_cast<uint64_t>(k),
                 FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force,
                                   Add(mouth, Scale(axis, reach * kPullAlong[k])), reach * kPullRadius[k],
                                   Scale(axis, -1.0f), look.fluidInhalePull * inhale * kPullShare[k], channels));
    }
}

// ブレスの流れのエフェクト：口先に置き、局所の +Z を吐く向きへ向ける（粒は世界に残るので、頭を振ると流れが遅れて
// 曲がる）。吐き終えた後も、出ている煙が消えるまで（kBreathLingerSeconds）量 0 のまま残す。
void PlaceBreath(HIKARI::WorldView& world, const SerpentState* serpent, SerpentLook& look, float dt) {
    SerpentFluidState& fluid = look.state.fluid;
    const float power = serpent != nullptr && look.lookEnabled && serpent->mode == SerpentMode::Arena
                            ? Clamp01(serpent->breath)
                            : 0.0f;
    fluid.breathIdle = power > 0.0f ? 0.0f : fluid.breathIdle + dt;
    const bool over = power <= 0.0f && fluid.breathIdle > kBreathLingerSeconds;
    if (serpent == nullptr || !look.breathEffect.IsSet() || (power <= 0.0f && !fluid.breathVfx.IsValid()) || over) {
        StopOne(world, fluid.breathVfx);
    } else {
        const Vec3 forward = Normalize(serpent->breathAxis, Vec3{0.0f, 0.0f, 1.0f});
        Vec3 up = Difference(Vec3{0.0f, 1.0f, 0.0f}, Scale(forward, forward.y));
        up = Normalize(up, Vec3{1.0f, 0.0f, 0.0f});
        HIKARI::GameProjectTransform at{};
        at.position = serpent->breathMouth;
        at.rotation = RotationFromAxes(Cross(up, forward), up, forward);
        at.scale = {1.0f, 1.0f, 1.0f};
        HIKARI::GameProjectVfxParameterOverrides parameters{};
        VfxParameters::SetFloat(parameters, "input.power", power);
        const bool playing = fluid.breathVfx.IsValid();
        if (!VfxPlayback::PlayOrUpdate(world, fluid.breathVfx, look.breathEffect, at, parameters) && playing)
            fluid.breathVfx = {};
    }
    // 地面を這う火の波：吐いた火が地面に着いた所に置き、吐く向き（水平）へ向ける。粒は地面との当たり（画面の深度）に
    // 頼らず、はじめから地面に沿って流れる（低い所から見ると、深度の当たりは外れて、粒が地面の下へ抜ける）。吐き終えた
    // 後は、置いた所から動かさずに、量 0 のまま残す。
    if (serpent == nullptr || !look.breathGroundEffect.IsSet() ||
        (power <= 0.0f && !fluid.breathGroundVfx.IsValid()) || over) {
        StopOne(world, fluid.breathGroundVfx);
        return;
    }
    if (power > 0.0f) {
        fluid.breathGroundAt = serpent->breathLand;
        fluid.breathGroundFlat =
            Normalize(Vec3{serpent->breathAxis.x, 0.0f, serpent->breathAxis.z}, fluid.breathGroundFlat);
    }
    const Vec3 flat = fluid.breathGroundFlat;
    const Vec3 worldUp{0.0f, 1.0f, 0.0f};
    HIKARI::GameProjectTransform land{};
    land.position = fluid.breathGroundAt;
    land.rotation = RotationFromAxes(Cross(worldUp, flat), worldUp, flat);
    land.scale = {1.0f, 1.0f, 1.0f};
    HIKARI::GameProjectVfxParameterOverrides landParameters{};
    VfxParameters::SetFloat(landParameters, "input.power", power);
    const bool landPlaying = fluid.breathGroundVfx.IsValid();
    if (!VfxPlayback::PlayOrUpdate(world, fluid.breathGroundVfx, look.breathGroundEffect, land, landParameters) &&
        landPlaying)
        fluid.breathGroundVfx = {};
}

} // namespace

bool SerpentFluid::SmokeBody(const SerpentLook& look) {
    return look.fluidEnabled && look.coreEnabled && !look.coreSolidBody && look.coreHeadSmokeEffect.IsSet() &&
           look.fluidChunkEffect.IsSet();
}

void SerpentFluid::Stop(HIKARI::WorldView& world, SerpentLook& look) {
    StopOne(world, look.state.fluid.stageVfx);
    StopOne(world, look.state.fluid.bodyVfx);
    StopOne(world, look.state.fluid.headVfx);
    StopOne(world, look.state.fluid.coilVfx);
    StopOne(world, look.state.fluid.wallVfx);
    StopOne(world, look.state.fluid.inhaleStreakVfx);
    StopOne(world, look.state.fluid.inhaleFlowVfx);
    StopOne(world, look.state.fluid.breathVfx);
    StopOne(world, look.state.fluid.breathGroundVfx);
    StopChunks(world, look.state.fluid, 0);
    look.state.fluid.bodyPlaced = false;
    look.state.fluid.coilActive = false;
}

void SerpentFluid::Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, const Serpent* rules,
                        const SerpentState* serpent, SerpentLook& look, float dt) {
    SerpentFluidState& fluid = look.state.fluid;
    dt = std::max(dt, 0.0f);
    PlaceBreath(world, serpent, look, dt);
    const bool alive = look.fluidEnabled && look.lookEnabled && serpent != nullptr &&
                       serpent->mode != SerpentMode::Hidden && serpent->presence > 0.0f && serpent->spineCount >= 2 &&
                       serpent->bodyRadius > 0.0f;
    const bool scripted = alive && serpent->mode == SerpentMode::Scripted;
    // 演出の間だけ太い。隠れている間は演出の太さにしておく（現れた瞬間から太い）。
    const float wantScale = look.fluidEnabled ? look.fluidShowRadiusScale : 1.0f;
    if (!alive)
        fluid.radiusScale = wantScale;
    else
        fluid.radiusScale =
            Approach(fluid.radiusScale, scripted ? wantScale : look.fluidChaseRadiusScale,
                     serpent->mode == SerpentMode::Arena ? kArenaRadiusSeconds : kRadiusSeconds, dt);

    // 舞台の域：決まった道筋をたどっている間と、その後、残った煙が消えるまで。
    const bool stageKnown = rules != nullptr && rules->stageKnown && look.fluidStageEffect.IsSet();
    if (scripted && stageKnown)
        fluid.stageIdleSeconds = 0.0f;
    else
        fluid.stageIdleSeconds += dt;
    const bool stageWanted = look.fluidEnabled && stageKnown &&
                             (scripted || (fluid.stageVfx.IsValid() &&
                                           fluid.stageIdleSeconds < look.fluidStageLingerSeconds));
    if (stageWanted) {
        // 演出が終わったら（戦いに入ったら）、舞台に残った煙を資産の Release の箱で消してから、域を止める。
        HIKARI::GameProjectTransform transform{};
        transform.position = rules->stageOrigin;
        transform.rotation = Quat{0.0f, std::sin(rules->stageYaw * 0.5f), 0.0f, std::cos(rules->stageYaw * 0.5f)};
        transform.scale = {1.0f, 1.0f, 1.0f};
        HIKARI::GameProjectVfxParameterOverrides parameters{};
        VfxParameters::SetBool(parameters, "input.release", !scripted);
        const bool playing = fluid.stageVfx.IsValid();
        if (!VfxPlayback::PlayOrUpdate(world, fluid.stageVfx, look.fluidStageEffect, transform, parameters) && playing)
            fluid.stageVfx = {};
    } else {
        StopOne(world, fluid.stageVfx);
    }
    // 吸い込みの間の域（締めの演出）：大蛇が入りきった後も、残った煙が口へ流れ込むまで残る。
    const bool absorbOn = PlaceAbsorb(world, serpent, look, dt);

    // 体をすべて流体の煙で作る：胴と尾は、一節ぶんの煙の源を並べる。
    const bool chunked = SmokeBody(look);
    if (!alive) {
        StopOne(world, fluid.bodyVfx);
        StopOne(world, fluid.headVfx);
        StopOne(world, fluid.coilVfx);
        StopOne(world, fluid.wallVfx);
        StopOne(world, fluid.inhaleStreakVfx);
        StopOne(world, fluid.inhaleFlowVfx);
        StopChunks(world, fluid, 0);
        fluid.bodyPlaced = false;
        fluid.coilActive = false;
        // 体をすべて流体の煙で作る時は、現れる時に煙の管を見せない（流体が覆えない間だけ、後から出す）。
        fluid.core = chunked ? look.fluidCoreScale : Approach(fluid.core, 1.0f, kCoreSeconds, dt);
        fluid.coverArc = 0.0f;
        fluid.coverFrom = 0.0f;
        fluid.tube = 0.0f;
        fluid.tubeHold = 0.0f;
        fluid.sent = 0;
        if (absorbOn && serpent != nullptr && serpent->mode == SerpentMode::Absorbed) {
            Sender sender{world, owner.GetHandle(), fluid};
            fluid.accepted = true;
            EmitAbsorb(sender, look, nullptr, 0.0f, 0.0f, 0.0f, dt);
            fluid.sent = sender.sent;
        }
        return;
    }

    const Path path = SerpentSpinePath::Build(*serpent, serpent->headPosition);
    const Vec3 forward = Normalize(serpent->headForward, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 back = Scale(forward, -1.0f);
    // 頭の形の向き（見る向き）。forward・back は進む向き（頭が押しのける煙と、行く先を開ける所）。
    const Vec3 face = Normalize(FaceForward(*serpent), forward);
    const bool stageOn = fluid.stageVfx.IsValid();
    // 舞台の域で体を作るのは、決まった道筋をたどっている間だけ。戦いに入ったら、頭がまだ舞台の箱の中にいても、すぐ体に
    // 付いて動く域へ移る（舞台の域は粗く、流れも弱まらないので、戦いの始めの体が角ばって乱れる）。
    const bool headInStage = stageOn && scripted && InStage(*rules, look, serpent->headPosition, 0.0f);

    const float radius = serpent->bodyRadius * look.lookRadiusScale * fluid.radiusScale;
    const float headRadius = radius * look.lookHeadScale;
    const float bodyLength = std::min(path.total, serpent->bodyLength);
    // 体をすべて流体の煙で作る時：胴と尾の節を置く所を先に決める（体に付いて動く域は、節が並び終わる所までの長さから、
    // 中心を置く所を決める）。
    SerpentBodyModels::SmokePiece pieces[kSerpentChunkCapacity];
    float piecesEnd = 0.0f;
    const int placed = chunked
                           ? SerpentBodyModels::SmokePieces(*serpent, look, radius, path, bodyLength,
                                                            std::clamp(look.fluidChunkCount, 2, kSerpentChunkCapacity),
                                                            pieces, piecesEnd)
                           : 0;
    const float emitLength = chunked ? std::clamp(piecesEnd, std::min(5.0f, bodyLength), bodyLength)
                                     : std::min(bodyLength, std::max(look.fluidEmitLength, 5.0f));

    // 島の上の戦いで弱った体：HP が減るほど体の煙が薄くなり（頭は半分だけ）、胴と尾の決まった節から順に穴が空く。
    const float health = serpent->mode == SerpentMode::Arena ? Clamp01(serpent->health) : 1.0f;
    const float hurt = Lerp(Clamp01(look.fluidHurtAmount), 1.0f, health);
    const float holes = Clamp01(look.fluidHurtHoles) * (1.0f - health);
    // 体をすべて煙で見せる時：頭は、頭のモデルの輪郭に煙を満たす域で作る（雲海の下では出さない）。
    const bool smokeHead = look.coreEnabled && !look.coreSolidBody && look.coreHeadSmokeEffect.IsSet();
    const float headWhole =
        smokeHead
            ? Lerp(hurt, 1.0f, 0.5f) * Clamp01(serpent->presence) * std::max(look.coreHeadSmokeAmount, 0.0f) *
                  Smoothstep((serpent->headPosition.y - look.lookSeaHeight) / std::max(look.lookSeaFade * 0.25f, 0.5f))
            : 0.0f;
    // 隙の間は、頭を包む煙だけを薄くする（目と頭の中の火が見える）。
    const float headAmount = headWhole * Lerp(1.0f, Clamp01(look.exposedHeadSmoke), Clamp01(serpent->exposed));
    // 頭の火の強さ：島の上の戦いは規則が決め、それ以外（入りの演出・追跡戦）は決まった値。吠えた時は強まる。
    float headFire = serpent->mode == SerpentMode::Arena ? Clamp01(serpent->fire) : Clamp01(look.headFireShow);
    if (serpent->roarSeconds >= 0.0f)
        headFire = std::max(headFire, 1.0f - Clamp01(serpent->roarSeconds / kRoarFireSeconds));
    // 予備の間の燃え上がり（島の上の戦いだけ）：火の量・輪郭の火・燃え広がる広さ・目を、ふだんの上限より強くする。
    const float flare = serpent->mode == SerpentMode::Arena ? Clamp01(serpent->windup) : 0.0f;
    if (headAmount > 0.0f)
        PlaceHead(world, *serpent, look, radius, headAmount,
                  // 燃える目は、火が強まるほど燃え上がる（技のための間に、目で分かる）。
                  headWhole * (std::max(look.headEyeIdle, 0.0f) + std::max(look.headEyeFlare, 0.0f) * headFire +
                               std::max(look.headWindupEyes, 0.0f) * flare),
                  headWhole * std::max(look.headFireShell, 0.0f) * headFire *
                      (1.0f + std::max(look.headWindupShell, 0.0f) * flare),
                  // ふだん（外周を回る弱い火）は後ろ頭だけが燃え、火が強まるにつれて目の後ろまで燃え広がる（顔は燃やさない）。
                  Lerp(Lerp(Clamp01(look.headFireSpread), Clamp01(look.headFireSpreadMax),
                            Smoothstep((headFire - kFireSpreadFrom) / (1.0f - kFireSpreadFrom))),
                       std::max(Clamp01(look.headWindupSpread), Clamp01(look.headFireSpreadMax)), flare));
    else
        StopOne(world, fluid.headVfx);

    // 体に付いて動く域へ入れる煙は、頭が速すぎる間は止める（域が 60 m/秒より速く動くと、エンジンが域の速さを見積もらなく
    // なり、置いて行くはずの煙が域と一緒に流れる）。舞台の域は動かないので、速さに関係なく入れる。
    // 速さは胴の速さで見る（首の構えの間は、頭だけが速く動いても、胴の煙はそのまま置ける）。
    const float slow =
        1.0f - Smoothstep((serpent->bodySpeed - (look.fluidBodyMaxSpeed - 6.0f)) / 6.0f);
    const float fastLimit = serpent->mode == SerpentMode::Arena ? kArenaFastSeconds : kBodyFastSeconds;
    // 体に付いて動く域：頭が舞台の域の外にいる間。速すぎる状態が続く間は、域そのものを消す（域は舞台の域と同じ通り道で
    // 受けるので、まだ舞台の域の中にいる点が入れた煙まで受け取り、その煙が丸い塊のまま体に貼り付いて飛ぶ）。遅くなったら
    // 出し直す。
    fluid.bodyFastSeconds = slow > 0.0f ? 0.0f : fluid.bodyFastSeconds + dt;
    // 島の上の戦いは、体が短いので域を体の真ん中に置く（首も尾も域に入る。頭の側へ寄せすぎた狙いだと首の煙が切れ、
    // 頭と体が離れて見える）。
    // 入りの演出の終わり（にらむ所。頭はほとんど止まっている）：体に付いて動く域を先に出し、舞台の域と重ねて体の煙で
    // 満たしておく（戦いに入った瞬間に空の域へ移ると、体の煙がいったん消えて、舞台に残った煙だけが漂って見える）。
    // 域は、始めから戦いの置き方で置く（戦いに入った瞬間に、煙の入った域が頭の方へ滑らない）。
    const bool prefill = scripted && serpent->glareSeconds >= 0.0f;
    // 島の上の戦いでは、技の間も同じ置き方のまま（頭の側へ寄せると、後ろの体が域の端から出て、煙が薄くなる）。
    const float wantShare = serpent->coiling                                 ? kCoilAnchorShare
                            : serpent->mode == SerpentMode::Arena || prefill ? look.fluidBodyArenaShare
                            : serpent->headFocus                             ? look.fluidBodyFocusShare
                                                                             : look.fluidBodyAnchorShare;
    fluid.anchorShare =
        fluid.anchorShare < 0.0f
            ? wantShare
            : Approach(fluid.anchorShare, wantShare, serpent->coiling ? kCoilAnchorSeconds : kAnchorShareSeconds, dt);
    // 吸い込みの間は、吸い込みの域だけにする（始まる前は、先に出してある吸い込みの域と重ねて、煙を満たしておく）。
    const bool absorbed = absorbOn && serpent->mode == SerpentMode::Absorbed;
    // 巻き付いた後：島の真ん中に置く動かない域を、体に付いて動く域の代わりに使う。巻き付きの始めに先に出すが（出す瞬間の
    // 重さを、命中の止めの間に済ませる）、降りて来るまでは煙の無い所へ退けて休ませる：2 つの域を同時に解くと、GPU が
    // 混んでいる時に、エンジンが流体の予算を超えた域を止め、飛んでいる体の煙が消える。叩きつける少し前に島へ置いて、降りて
    // 来る体の煙で満たし、叩きつけた時に入れ替える。
    const bool coilWanted = look.fluidCoilEffect.IsSet() && serpent->mode == SerpentMode::Arena &&
                            (serpent->coiling || serpent->coiled);
    if (coilWanted) {
        const bool landing = serpent->coiled || serpent->coilLanding;
        fluid.coilCenter = {serpent->wallCenter.x,
                            serpent->wallCenter.y + look.fluidCoilHeight - (landing ? 0.0f : kCoilParkMeters),
                            serpent->wallCenter.z};
        Place(world, fluid.coilVfx, look.fluidCoilEffect, fluid.coilCenter, Quat{0.0f, 0.0f, 0.0f, 1.0f});
        fluid.coilAgeSeconds = landing ? fluid.coilAgeSeconds + dt : 0.0f;
    } else {
        StopOne(world, fluid.coilVfx);
        fluid.coilAgeSeconds = 0.0f;
    }
    // 輪の壁の域：巻き付く動きの間に先に出しておく（出す瞬間の重さを、叩きつけの前に済ませる）。
    const bool wallWanted = look.fluidWallEnabled && look.fluidWallEffect.IsSet() &&
                            serpent->mode == SerpentMode::Arena && (serpent->coiling || serpent->coiled);
    if (wallWanted) {
        if (!fluid.wallVfx.IsValid())
            fluid.wallCenter = {serpent->wallCenter.x, serpent->wallCenter.y + look.fluidWallHeight,
                                serpent->wallCenter.z};
        Place(world, fluid.wallVfx, look.fluidWallEffect, fluid.wallCenter, Quat{0.0f, 0.0f, 0.0f, 1.0f});
    } else {
        StopOne(world, fluid.wallVfx);
    }
    fluid.coilActive = coilWanted && serpent->coiled && fluid.coilVfx.IsValid();
    if (fluid.coilActive) {
        if (fluid.bodyVfx.IsValid())
            GameLog::InfoBounded<160>("Serpent", "FluidCoilTakeOver age=%.2f", static_cast<double>(fluid.coilAgeSeconds));
        StopOne(world, fluid.bodyVfx);
        fluid.bodyPlaced = false;
    } else if (look.fluidBodyEffect.IsSet() && (!headInStage || prefill) && !absorbed &&
               fluid.bodyFastSeconds < fastLimit) {
        PlaceBody(world, path, emitLength, look, serpent->headPosition, serpent->coiling, dt);
    } else {
        if (fluid.bodyPlaced && fluid.bodyFastSeconds >= fastLimit)
            GameLog::InfoBounded<128>("Serpent", "FluidBodyFast speed=%.1f", static_cast<double>(serpent->bodySpeed));
        StopOne(world, fluid.bodyVfx);
        fluid.bodyPlaced = false;
    }
    const bool bodyOn = fluid.coilActive || fluid.bodyVfx.IsValid();
    // 出し直した域は空なので、煙が満ちるまでは煙の管で体を見せる（すぐ消すと、遠くの体が一瞬まるごと消える）。
    // 島の真ん中の域は、巻き付く間に先に満たしてあり、動かないので、頭の速さにも関わらない。
    const bool filled = (fluid.coilActive ? fluid.coilAgeSeconds : fluid.bodyAgeSeconds) >=
                        std::max(look.fluidBodyFillSeconds, 0.0f);
    const bool covered = headInStage || absorbed || (bodyOn && filled && (fluid.coilActive || slow > 0.5f));
    fluid.core = Approach(fluid.core, covered ? look.fluidCoreScale : 1.0f, kCoreSeconds, dt);

    const float tailLength = std::max(std::min(look.lookTailLength, bodyLength * 0.6f), 0.05f);
    const float presence = Clamp01(serpent->presence);
    const float seaFade = std::max(look.lookSeaFade * 0.25f, 0.5f);
    const Vec3 carried = Scale(forward, serpent->speed * Clamp01(look.fluidCarry));
    // 舞台の域：頭が域を出た後（逃げる所）に、まだ域の中を通っている体は、速すぎる間は煙を足さない（先に通った所の
    // 煙が残っている）。頭が域の中にいる間（噴き上がる所・回る所）は、速さに関係なく入れる。
    const float trailing =
        headInStage ? 1.0f : 1.0f - Smoothstep((serpent->speed - (kSweepSpeed - kSweepFade)) / kSweepFade);
    // その点に入れる割合：雲海の下は入れない。舞台の域の外は、頭の速さで絞る。
    const auto gate = [&](Vec3 at) {
        const float sea = Smoothstep((at.y - look.lookSeaHeight) / seaFade);
        // 吸い込みの域は動かず、体は口へ滑るだけなので、速さでは絞らない。
        if (absorbOn && InBox(fluid.absorbCenter, look.fluidAbsorbSize, at))
            return presence * sea;
        if (absorbed)
            return 0.0f;
        if (stageOn && scripted && InStage(*rules, look, at, 0.0f))
            return presence * sea * trailing;
        if (fluid.coilActive)
            return presence * sea * hurt * InsideBody(look, at);
        // 巻き付きの間は、先に出してある島の真ん中の域の中の胴にも入れる（天へ伸びる間、地の近くに残る胴は、そちらの煙に
        // なる）。
        const float still = fluid.coilVfx.IsValid() ? InsideStill(look, at) : 0.0f;
        return presence * sea * slow * hurt * (bodyOn ? std::max(InsideBody(look, at), still) : still);
    };
    // 中の実体（頭・体・尾のモデル）がある時：流体の煙は、頭と体が通る所に置いて行く。体は頭の通った道をたどるので、
    // 置いた煙の中を体が通り続け、煙がそのまま竜の体になる。強い押しは入れない（頭の後ろと体から押しのける・噴き出させる
    // のをやめる。流体の域では、一度付いた流れが何秒も残る：弱めるのは資産の弱い drag だけで、舞台の域には無い）。
    // こぶごとに決まった向きへ弱く押して、煙を膨らませる。
    const bool solid = look.coreEnabled;
    const float coat = solid ? std::max(look.coreCoatRate, 0.0f) : 1.0f;
    const float headBack = solid ? SerpentBodyModels::HeadBack(look, radius) : 0.0f;
    const float neck = SerpentBodyModels::BodyRadius(look, radius, bodyLength, headBack);
    const float headScale = SerpentBodyModels::HeadScale(look, radius);
    const Vec3 headUp = solid ? SerpentBodyModels::HeadUp(*serpent, look) : Vec3{0.0f, 1.0f, 0.0f};
    const float carry = solid ? Clamp01(look.coreCoatCarry) : 0.0f;
    // 体を包む煙の管の太さ（煙の芯の半径に対する倍率）。
    const float skin = solid ? std::max(look.coreShellScale, 1.0f) : 1.0f;
    // 入れる煙の勢いは、体の太さに合わせる（太い体ほど、大きく膨らませる）。演出の間は fluidShowScatter を掛ける。
    const float thick = radius / std::max(serpent->bodyRadius, 0.05f) *
                        (scripted ? std::max(look.fluidShowScatter, 0.0f) : 1.0f) *
                        (solid ? std::max(look.coreCoatScatter, 0.0f) : 1.0f);

    Sender sender{world, owner.GetHandle(), fluid};
    fluid.accepted = true;
    if (absorbed)
        EmitAbsorb(sender, look, &path, bodyLength, radius, serpent->absorbSurge, dt);
    if (fluid.wallVfx.IsValid() && serpent->coiled) {
        EmitWall(sender, *serpent, look, dt);
    } else {
        fluid.wallSeconds = 0.0f;
        fluid.wallFront = 0.0f;
    }
    EmitInhale(world, sender, *serpent, look);
    // 隙の間：頭の中に熱い煙を灯す（頭の煙の域。薄くなった煙の奥で、目の後ろが光る）。
    if (smokeHead && serpent->exposed > 0.0f && look.exposedCoreHeat > 0.0f)
        sender.Emit(kExposeCoreId, SerpentBodyModels::SmokeHeadPoint(*serpent, look, radius, kExposeCoreAt),
                    headScale * std::max(look.exposedCoreRadius, 0.05f),
                    look.exposedCoreStrength * Clamp01(serpent->exposed), kStill, look.exposedCoreHeat,
                    FluidChannels::kSerpentHead);
    // 頭の火：口の中・口の端・頭の上で燃える（頭の煙の域へ燃料を入れ、域の燃焼が炎と煤の煙にする）。
    if (smokeHead && headAmount > 0.0f && look.headFireFuel > 0.0f) {
        const float fire = headFire;
        const float inhaling = serpent->mode == SerpentMode::Arena ? Clamp01(serpent->inhale) : 0.0f;
        const float fireRadius = headScale * std::max(look.headFireRadius, 0.05f);
        const Vec3 rise{0.0f, std::max(look.headFireRise, 0.0f), 0.0f};
        uint64_t id = kFireBase;
        for (const FirePoint& point : kFirePoints) {
            // 口の線の火は、火が強まってから漏れ始める（ふだんの顔は黒い煙のまま）。
            const float lipFrom = Clamp01(look.headFireLipFrom);
            const float share = point.crest ? std::max(look.headFireCrest, 0.0f) * Lerp(0.5f, 1.0f, fire)
                                            : Smoothstep((fire - lipFrom) / std::max(1.0f - lipFrom, 0.01f));
            const Vec3 at = SerpentBodyModels::SmokeHeadPoint(*serpent, look, radius,
                                                              Vec3{point.side, point.up, point.forward});
            // 口の線の火は、見る向きへ噴き出す（火が強いほど遠くへ。開いた口から火を吐いて見える）。頭の上の
            // 火は、上へ昇るだけ。
            // 逆吸いで吸っている間は、口の火も口の奥へ引き込まれる。
            const float jet = std::max(look.headFireJet, 0.0f) * fire * (1.0f - (1.0f + kInhaleFireBack) * inhaling);
            const Vec3 velocity = point.crest ? Add(rise, Scale(face, -kCrestBackShare * std::max(look.headFireRise, 0.0f)))
                                              : Add(Scale(face, jet), Scale(rise, 0.3f * (1.0f - inhaling)));
            sender.Fuel(id++, at,
                        fireRadius * point.size * (point.crest ? 1.0f : std::max(look.headFireLipRadius, 0.1f)),
                        look.headFireFuel * fire * share * point.amount * headWhole *
                            (1.0f + std::max(look.headWindupFuel, 0.0f) * flare),
                        velocity, look.headFireHeat,
                        FluidChannels::kSerpentHead);
        }
    }
    // ブレス：口先から、吐く向きへ火と黒煙を噴く（頭の煙の域の前の端まで届く。その先は、SerpentMistFluid が
    // プレイヤーのまわりの煙の域へ、地面を這う煙を入れる）。
    if (smokeHead && headAmount > 0.0f && serpent->mode == SerpentMode::Arena && serpent->breath > 0.0f) {
        const float power = Clamp01(serpent->breath);
        const Vec3 axis = Normalize(serpent->breathAxis, face);
        const Vec3 mouth = SerpentBodyModels::SmokeHeadPoint(*serpent, look, radius, kBreathMouthAt);
        const float jet = headScale * std::max(look.breathJetRadius, 0.05f);
        const Vec3 blow = Scale(axis, std::max(look.breathJetSpeed, 0.0f));
        sender.Fuel(kBreathJetBase, mouth, jet, look.breathJetFuel * power, blow, look.headFireHeat,
                    FluidChannels::kSerpentHead);
        sender.Emit(kBreathJetBase + 1u, Add(mouth, Scale(axis, headScale * kBreathSmokeAhead)), jet * 1.4f,
                    look.breathJetSmoke * power, Scale(blow, 0.85f), 0.3f, FluidChannels::kSerpentHead);
        sender.Fuel(kBreathJetBase + 2u, Add(mouth, Scale(axis, headScale * kBreathFarAhead)), jet * 1.2f,
                    look.breathJetFuel * 0.6f * power, blow, look.headFireHeat, FluidChannels::kSerpentHead);
    }
    // 頭への命中：隙の間と、強い弾（目覚めた砲撃。隙の外でも）は、当たった所で熱い煙を短く光らせる。煙は押さない
    // （命中で煙を吹き飛ばすと、頭の煙が散って形が崩れる）。
    if (serpent->hitSerial != fluid.hitSerial) {
        fluid.hitSerial = serpent->hitSerial;
        fluid.hitOffset = Difference(serpent->hitAt, serpent->headPosition);
        fluid.hitStrong = serpent->hitStrong;
        if (serpent->hitStrong || serpent->hitExposed)
            fluid.hitSeconds = 0.0f;
    }
    if (fluid.hitSeconds >= 0.0f) {
        const bool strong = fluid.hitStrong;
        const float length = std::max(strong ? look.strongHitFlashSeconds : look.hitFlashSeconds, 0.02f);
        const float fade = 1.0f - Clamp01(fluid.hitSeconds / length);
        const float heat = strong ? look.strongHitFlashHeat : look.hitFlashHeat;
        if (smokeHead && heat > 0.0f)
            sender.Fuel(kHitFlashId, Add(serpent->headPosition, fluid.hitOffset),
                        headScale * std::max(look.hitBurstRadius, 0.1f) * kHitFlashShare *
                            (strong ? std::max(look.strongHitRadius, 0.1f) : 1.0f),
                        look.hitFlashStrength * (strong ? std::max(look.strongHitFlashScale, 0.0f) : 1.0f) * fade,
                        Scale(Normalize(fluid.hitOffset, Vec3{0.0f, 1.0f, 0.0f}), std::max(look.hitFlashJet, 0.0f)),
                        heat, FluidChannels::kSerpentHead);
        fluid.hitGlow = fade;
        fluid.hitSeconds += dt;
        if (fluid.hitSeconds >= length)
            fluid.hitSeconds = -1.0f;
    } else {
        fluid.hitGlow = 0.0f;
    }
    // 頭が地面に叩きつけられた：地を這って四方へ広がる煙（体の煙の域）と、地の霧・輪の壁の煙を押しのける押し（1 度）。
    if (serpent->slamSerial != fluid.slamSerial) {
        fluid.slamSerial = serpent->slamSerial;
        fluid.slamSeconds = 0.0f;
        fluid.slamAt = serpent->slamAt;
        sender.Burst(kSlamFogId, fluid.slamAt, look.fluidSlamFogRadius * std::clamp(serpent->slamScale, 0.2f, 1.0f),
                     look.fluidSlamFogPush, Vec3{},
                     FluidChannels::kFog | FluidChannels::kSerpentWall | FluidChannels::kSerpentMist);
    }
    const float slamSeconds = std::max(look.fluidSlamSeconds, 0.0f);
    if (fluid.slamSeconds >= 0.0f && fluid.slamSeconds < slamSeconds) {
        const float t = fluid.slamSeconds / slamSeconds;
        const float reach = std::max(look.fluidSlamReach, 1.0f);
        // 外へ滑る源：はじめ速く、だんだん遅く（EaseOut）。速さはその微分。
        const float out = reach * EaseOut(t);
        const float speed = 2.0f * reach * (1.0f - t) / slamSeconds;
        const float fade = 1.0f - t;
        const float r = std::max(look.fluidSlamRadius, 0.1f) * Lerp(0.8f, 1.3f, t);
        const int points = std::clamp(look.fluidSlamPoints, 0, kSlamLimit);
        const Vec3 at0 = fluid.slamAt;
        for (int k = 0; k < points; ++k) {
            const float jitter = SerpentHash::Unit(SerpentHash::Mix(fluid.slamSerial, static_cast<uint32_t>(k) + 7u));
            const float angle = kTau * (static_cast<float>(k) + 0.6f * jitter) / static_cast<float>(points);
            const Vec3 side{std::cos(angle), 0.0f, std::sin(angle)};
            const Vec3 at = Add(at0, Add(Scale(side, out), Vec3{0.0f, kSlamLift, 0.0f}));
            sender.Emit(kSlamBase + static_cast<uint64_t>(k), at, r,
                        look.fluidSlamDensity * std::max(speed, kMinPassSpeed) / (2.0f * r * kFalloffMean) * fade *
                            gate(at),
                        Add(Scale(side, speed * 0.6f), Vec3{0.0f, 0.8f, 0.0f}), 0.3f);
        }
        if (look.fluidSlamSwell > 0.0f) {
            FluidSubmit::Send(world, owner.GetHandle(), kSlamSwellId,
                              FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force,
                                                Add(at0, Vec3{0.0f, 1.0f, 0.0f}), 2.5f, Vec3{},
                                                look.fluidSlamSwell * fade, FluidChannels::kSerpentBody),
                              fluid.accepted);
            ++sender.sent;
        }
        fluid.slamSeconds += dt;
    } else if (fluid.slamSeconds >= slamSeconds) {
        fluid.slamSeconds = -1.0f;
    }
    // 煙のこぶ：頭の道のりを fluidLumpLength で刻む。頭から arc (m) 後ろの点は、頭がそこを通った時のこぶを使う。
    fluid.travel = std::fmod(fluid.travel + serpent->speed * dt, kTravelWrap);
    const float lumpLength = std::max(look.fluidLumpLength, 1.0f);
    const auto lumpAt = [&](float arc) {
        return LumpAt((fluid.travel - arc) / lumpLength, look.fluidLumps, look.fluidOrbitVary);
    };
    const auto around = [](Vec3 normal, Vec3 binormal, float angle) {
        return Add(Scale(normal, std::cos(angle)), Scale(binormal, std::sin(angle)));
    };

    // 頭：通った所に、中心で fluidHeadDensity の煙を置く。頭の中心より少し後ろから（頭の丸い形を煙で覆い、目は煙の
    // 縁から光らせる）。
    // 球は頭より少し細くし、こぶの向きへ少しずらす。残りの太さは、すぐ後ろの押しのけの点で作る（跡が丸い管にならない）。
    if (!solid) {
        const Lump lump = lumpAt(headRadius * kHeadCoreBack);
        Vec3 normal{}, binormal{};
        Frame(back, normal, binormal);
        const float r = headRadius * kHeadCoreRadius * lump.size;
        const Vec3 at = Add(serpent->headPosition,
                            Add(Scale(back, headRadius * kHeadCoreBack),
                                Scale(around(normal, binormal, lump.angle), headRadius * kHeadLean * lump.off)));
        const float pass = std::max(serpent->speed, kMinPassSpeed) / (2.0f * r * kFalloffMean);
        sender.Emit(kHeadId, at, r, look.fluidHeadDensity * pass * Lerp(1.0f, lump.amount, 0.5f) * gate(at), carried,
                    look.fluidHeat);
    } else {
        // 中の実体がある時：頭も煙で包む。頭の上（角の間）と両頬と鼻の上に煙を置いて行く（置いた煙が、そのまま体になる）。
        // 口のまわりからは煙が漏れ、吠えた時は濃くなる（口は開かない）。
        const float pace = std::max(serpent->speed, kMinPassSpeed);
        // 頭を細かい域の煙で作っている時は、頭のまわりの粗い煙を置かない（頭と首の形に、粗い煙の玉が重なる）。
        if (look.coreManeSmoke > 0.0f && !smokeHead) {
            const Lump lump = lumpAt(0.0f);
            const Vec3 side = Cross(headUp, face);
            const float cover = Clamp01(look.coreHeadCover);
            for (int k = 0; k < kWrapPoints; ++k) {
                const float r =
                    headScale * Lerp(kWrapOpen.radius[k], kWrapFull.radius[k], cover) * (k == 0 ? lump.size : 1.0f);
                const Vec3 at =
                    Add(serpent->headPosition,
                        Scale(Add(Add(Scale(face, Lerp(kWrapOpen.forward[k], kWrapFull.forward[k], cover)),
                                      Scale(headUp, Lerp(kWrapOpen.up[k], kWrapFull.up[k], cover))),
                                  Scale(side, kWrapSide[k] * Lerp(kWrapOpen.side, kWrapFull.side, cover))),
                              headScale));
                // 番号は、中の実体が無い時の「頭」と「頭のすぐ後ろ」の物を使い回す（同時には出さない）。
                sender.Emit(k == 0 ? kHeadId : kBowBase + static_cast<uint64_t>(k), at, r,
                            look.fluidHeadDensity * look.coreManeSmoke * pace / (2.0f * r * kFalloffMean) * gate(at),
                            kStill, look.fluidHeat * kCoatHeat);
            }
        }
        if (look.coreMouthSmoke > 0.0f) {
            const float roar = SerpentBodyModels::Roar(*serpent, look);
            const float r = headScale * kMouthRadius;
            const Vec3 at = Add(serpent->headPosition,
                                Add(Scale(face, headScale * kMouthForward), Scale(headUp, headScale * kMouthUp)));
            sender.Emit(kMouthId, at, r,
                        look.fluidHeadDensity * look.coreMouthSmoke * (1.0f + look.coreMouthRoar * roar) * pace /
                            (2.0f * r * kFalloffMean) * gate(at),
                        kStill, look.fluidHeat);
        }
        // 頭の行く先を、先に開けておく（解いていない所へ入った煙は、四角く切れて消える）。そこの風も止める。
        const Vec3 ahead = Add(serpent->headPosition, Scale(forward, serpent->speed * kHeadOpenSeconds));
        sender.Emit(kHeadOpenId, ahead, headScale * kHeadOpenRadius, kHeadOpenStrength * gate(ahead), kStill, 0.0f);
    }

    // 頭のすぐ後ろ：頭が押しのけた煙が、外と後ろへ噴き出す（頭が速いほど強い）。
    if (!solid && look.fluidBowSpeed > 0.0f && look.fluidBowStrength > 0.0f) {
        Vec3 normal{}, binormal{};
        Frame(back, normal, binormal);
        const float fast = 0.35f + 0.65f * Clamp01(serpent->speed / kBowFullSpeed);
        const Lump lump = lumpAt(headRadius * 1.15f);
        for (int k = 0; k < kBowPoints; ++k) {
            // 点ごとに、大きさ・強さ・軸からの離れ方を、こぶごとに変える（跡が、互い違いのこぶの束になる）。
            const uint32_t seed = SerpentHash::Mix(lump.seed, static_cast<uint32_t>(k) + 91u);
            const float size = Lerp(0.38f, 0.85f, SerpentHash::Unit(SerpentHash::Mix(seed, 1u)));
            // 3 つに 1 つほどは、ほとんど出さない（こぶとこぶの間に谷ができる）。
            const float pick = SerpentHash::Unit(SerpentHash::Mix(seed, 2u));
            const float amount =
                pick < kLumpGapShare ? kLumpGapAmount : Lerp(0.7f, 1.9f, (pick - kLumpGapShare) / (1.0f - kLumpGapShare));
            const float off = Lerp(0.55f, 1.25f, SerpentHash::Unit(SerpentHash::Mix(seed, 3u)));
            const float angle = lump.angle + kTau * static_cast<float>(k) / static_cast<float>(kBowPoints) +
                                SerpentHash::Signed(SerpentHash::Mix(seed, 5u)) * 0.6f;
            const Vec3 out = around(normal, binormal, angle);
            const Vec3 at = Add(serpent->headPosition, Add(Scale(back, headRadius * 1.15f), Scale(out, headRadius * off)));
            const Vec3 velocity = Scale(Add(out, Scale(back, 0.5f)), look.fluidBowSpeed * thick * fast);
            sender.Emit(kBowBase + static_cast<uint64_t>(k), at, headRadius * size,
                        look.fluidBowStrength * amount * fast * gate(at), velocity, look.fluidHeat);
        }
    }

    // 胴と尾（体をすべて流体の煙で作る時）：一節ぶんの煙の源を、頭のすぐ後ろから尾の先まで並べる。源は体と一緒に背骨の上を
    // 滑り、通った所に煙を置いて行く（体は頭の通った道をたどるので、置いた煙の中を後ろの節が通り続ける）。
    // 節ごとに、煙を入れられているか（域の中か）を見て、頭の側から入れられていない節が続く長さ（首の空き）を測る。
    bool chunkAny = false;
    float chunkFront = 0.0f;
    float chunkWalked = 0.0f;
    Vec3 chunkPrevious = serpent->headPosition;
    const float hurry =
        serpent->presenting ? std::clamp(serpent->bodySpeed / kCoilSmokeSpeed, 1.0f, kCoilSmokeMax) : 1.0f;
    if (chunked) {
        const float jump = std::max(serpent->speed * dt * kChunkJumpScale, kChunkJumpMeters);
        for (int index = 0; index < placed; ++index) {
            const HIKARI::GameProjectTransform& transform = pieces[index].transform;
            HIKARI::GameProjectVfxPlaybackHandle& handle = fluid.chunkVfx[index];
            if (handle.IsValid() && Length(Difference(transform.position, fluid.chunkAt[index])) > jump) {
                StopOne(world, handle);
                ++fluid.traceChunkRestarts;
            }
            fluid.chunkAt[index] = transform.position;
            HIKARI::GameProjectVfxParameterOverrides parameters{};
            // 吸い込みの間は、口に近い節ほど煙を減らす（太い煙のまま口に届くと、口に入らず、ひょうたんにぶつかって見える）。
            const float thin = absorbed
                                   ? std::max(look.fluidAbsorbChunkAmount, 0.0f) *
                                         Lerp(Clamp01(look.fluidAbsorbNeckAmount), 1.0f,
                                              Smoothstep(Length(Difference(transform.position, fluid.absorbMouth)) /
                                                         std::max(look.fluidAbsorbNeckMeters, 1.0f)))
                                   : 1.0f;
            const float along = placed > 1 ? static_cast<float>(index) / static_cast<float>(placed - 1) : 0.0f;
            const bool hole = along < kHoleFrontShare &&
                              SerpentHash::Unit(SerpentHash::Mix(kHoleSeed, static_cast<uint32_t>(index))) < holes;
            const float open = gate(transform.position);
            chunkWalked += Length(Difference(transform.position, chunkPrevious));
            chunkPrevious = transform.position;
            // 首の空きは、域に入っているかだけで測る（速すぎて煙を止めている間は、どの節も同じなので、首の空きに数えない）。
            if (!chunkAny && bodyOn && InsideBody(look, transform.position) > 0.5f) {
                chunkAny = true;
                chunkFront = index == 0 ? 0.0f : chunkWalked;
            }
            const float chunkAmount = std::max(look.fluidChunkAmount, 0.0f) * thin * open * hurry *
                                      (hole ? Clamp01(look.fluidHurtHoleAmount) : 1.0f);
            VfxParameters::SetFloat(parameters, "input.amount", chunkAmount);
            if (index < kSerpentChunkCapacity)
                fluid.traceOpen[index] = static_cast<char>('0' + static_cast<int>(Clamp01(open) * 9.0f + 0.5f));
            const bool playing = handle.IsValid();
            if (!VfxPlayback::PlayOrUpdate(world, handle, look.fluidChunkEffect, transform, parameters) && playing)
                handle = {};
        }
        StopChunks(world, fluid, placed);
        fluid.tracePlacedMin = std::min(fluid.tracePlacedMin, placed);
        fluid.tracePlacedMax = std::max(fluid.tracePlacedMax, placed);
    } else {
        StopChunks(world, fluid, 0);
    }

    // 体：頭から尾へ並んだ点（頭の近くほど細かい）。点は頭と同じ速さで背骨の上を滑り、通る所のこぶに合わせて、
    // 煙を寄せる向き・背骨から離す距離・球の大きさ・濃さを変える。
    const int count = chunked ? 0 : std::clamp(look.fluidEmitters, 2, 22);
    float coverFrom = 0.0f;
    float coverArc = 0.0f;
    bool coverBegun = false;
    bool coverOpen = true;
    // 体をすべて流体の煙で作る時は、節ごとに見た分を使う（下の、点を並べる所は通らないので、ここで入れておかないと
    // 「どこも覆えていない」ことになり、煙の管が体じゅうに出たままになる）。
    if (chunked) {
        coverBegun = chunkAny;
        coverFrom = chunkFront;
    }
    const float rate = (scripted ? look.fluidShowBodyRate : look.fluidChaseBodyRate) * coat;
    // 並べ始める所（頭の中心から後ろへ）と、煙を入れる球の半径・背骨から離す距離（その所の体の太さに対する倍率）。
    const float lead = solid ? headBack + neck : headRadius * 1.2f;
    const float emitScale = solid ? look.coreCoatRadius : look.fluidEmitRadius;
    const float orbitScale = solid ? look.coreCoatOrbit : look.fluidOrbit;
    // 背の向き（中の実体がある時。頭から尾へ、最小の回転で運ぶ）。
    Vec3 dorsal = headUp;
    for (int k = 0; k < count; ++k) {
        const float from = std::pow(static_cast<float>(k) / static_cast<float>(count), kArcPower);
        const float to = std::pow(static_cast<float>(k + 1) / static_cast<float>(count), kArcPower);
        const float arc = emitLength * 0.5f * (from + to) + lead;
        if (arc >= bodyLength)
            break;
        const float spacing = emitLength * (to - from);
        const PathSample sample = At(path, arc, back);
        const float taper = std::pow(Clamp01((bodyLength - arc) / tailLength), 0.65f);
        // その所の体の太さ：中の実体がある時は、体を包む煙の管の太さ。
        const float local = solid ? SerpentBodyModels::BodyRadius(look, radius, bodyLength, arc) * skin
                                  : radius * std::max(taper, 0.25f);
        Vec3 normal{}, binormal{};
        Frame(sample.tangent, normal, binormal);
        const Lump lump = lumpAt(arc);
        // 煙を寄せる向き。中の実体がある時は、体をすっぽり包む大きい球を、背の側から左右へ振った向きへ少しずらして置く
        // （煙の体が、こぶごとに違う側へ盛り上がる）。後ろへ行くほど、振る幅を広げ、煙を濃く・太くする。
        Vec3 out{};
        const float rear = solid ? Smoothstep((arc - lead) / std::max(look.coreCoatGrow * bodyLength, 1.0f)) : 0.0f;
        // 中の実体がある時は、点を 1 つおきに「小さいこぶ」にする：小さい球を、背骨から遠くへ、こぶごと・点の組ごとに別の
        // 向きへ置き、外へ強めに押す（大きい球だけでは、煙の輪郭が大きい玉の並びになる）。
        const bool knot = solid && k % 2 == 1;
        const uint32_t knotSeed = SerpentHash::Mix(lump.seed, 40u + static_cast<uint32_t>(k % kKnotGroups));
        if (solid) {
            dorsal = SerpentBodyModels::Dorsal(dorsal, sample.tangent);
            const float swing =
                knot ? kPi * SerpentHash::Signed(knotSeed)
                     : Lerp(look.coreCoatSpread, kPi, rear) * SerpentHash::Signed(SerpentHash::Mix(lump.seed, 9u)) +
                           0.35f * look.fluidLumpSpread * std::sin(static_cast<float>(k) * kGoldenAngle);
            out = Add(Scale(dorsal, std::cos(swing)), Scale(Cross(dorsal, sample.tangent), std::sin(swing)));
        } else {
            out = around(normal, binormal,
                         lump.angle + look.fluidLumpSpread * std::sin(static_cast<float>(k) * kGoldenAngle));
        }
        // 所々で勢いよく噴き出す（向きと強さは点ごとに、時間で変わる）。中の実体がある時は、こぶごとに決める（後から来る点も
        // 同じ所では同じ向きへ押すので、体が通り過ぎる間、同じ所から煙が膨らみ続けて、大きいこぶに育つ）。
        const uint32_t gust =
            solid ? SerpentHash::Mix(knot ? knotSeed : lump.seed, 131u)
                  : SerpentHash::Mix(static_cast<uint32_t>(k) + 31u,
                                     static_cast<uint32_t>(look.state.seconds * std::max(look.fluidGustRate, 0.2f) +
                                                           static_cast<float>(k) * 0.37f));
        const Vec3 at = Add(sample.position,
                            Scale(out, knot ? look.coreKnotOrbit * local *
                                                  Lerp(0.8f, 1.2f, SerpentHash::Unit(SerpentHash::Mix(knotSeed, 2u)))
                                            : orbitScale * local * lump.off));
        const float open = gate(at);
        // 最初に煙を入れられた所から、続けて入れられている所までを、流体が覆っている区間とする。
        if (coverOpen && open > 0.5f) {
            if (!coverBegun) {
                coverBegun = true;
                coverFrom = k == 0 ? 0.0f : emitLength * from + lead;
            }
            coverArc = emitLength * to + lead;
        } else if (coverBegun) {
            coverOpen = false;
        }
        const float burst = knot ? Lerp(0.6f, 1.0f, SerpentHash::Unit(SerpentHash::Mix(gust, 1u)))
                                 : SerpentHash::Unit(SerpentHash::Mix(gust, 1u));
        const Vec3 gustDirection = Normalize(Add(SerpentHash::Direction(gust), Scale(out, knot ? 2.0f : 1.0f)), out);
        const float gustSpeed = look.fluidGustSpeed * (knot ? look.coreKnotPush : 1.0f);
        // 尾の方へ引く筋と、下へ垂れる幕（どちらも所々）。
        const float shed = look.fluidShedSpeed * SerpentHash::Unit(SerpentHash::Mix(gust, 3u));
        const float drip = look.fluidDripSpeed * (solid ? kSolidDrip : 1.0f) *
                           std::max(2.0f * SerpentHash::Unit(SerpentHash::Mix(gust, 4u)) - 1.0f, 0.0f);
        // 体と一緒に進む分：その所の体が進む向き（頭へ向かう向き）へ。
        const Vec3 along = solid ? Scale(sample.tangent, -serpent->speed * carry) : carried;
        const Vec3 velocity =
            Add(Add(Add(along, kStill), Scale(gustDirection, gustSpeed * thick * burst * burst)),
                Scale(Add(Add(Scale(Cross(sample.tangent, out), look.fluidSwirlSpeed), Scale(out, look.fluidPuffSpeed)),
                          Add(Scale(sample.tangent, shed), Vec3{0.0f, -drip, 0.0f})),
                      thick));
        const float lumpSize = solid ? Lerp(1.0f, lump.size, kSolidLumpVary) : lump.size;
        const float lumpAmount = solid ? Lerp(1.0f, lump.amount, kSolidLumpVary) : lump.amount;
        const float r = std::max(emitScale * local * lumpSize * (knot ? look.coreKnotRadius : 1.0f) *
                                     Lerp(1.0f, std::max(look.coreCoatRearRadius, 1.0f), rear),
                                 0.2f);
        const float grown = solid ? Lerp(Clamp01(look.coreCoatFront), 1.0f, rear) : 1.0f;
        sender.Emit(kBodyBase + static_cast<uint64_t>(k), at, r,
                    rate * grown * spacing / (2.0f * r) * taper * lumpAmount * open, velocity,
                    look.fluidHeat * (solid ? kCoatHeat : 1.0f));
    }
    // 尾まで覆えている時は、覆っている長さを区切らない。どこにも入れられなかった時は、体じゅうが覆えていない。
    fluid.coverArc = coverBegun && coverOpen ? bodyLength + 1000.0f : coverArc;
    // 島の上の戦い：域の端から出た首（流体が煙を入れられない所）は、煙の管で見せる（頭と体が離れて見えない）。
    // 見せ始めはすぐ、消すのは、首が域に入った状態が kTubeHoldSeconds 続いてから。その間、見せる長さは縮めない
    // （境の上で、煙の管が点いたり消えたり・伸び縮みしたりしない。覆えた所に重なった管は、流体の煙に隠れる）。
    // 体をすべて流体の煙で作る時に、どの節も域に入っていない間（域を出し直した直後など）は、体じゅうの管（fluid.core）に
    // 任せる（ここで体じゅうを「首の空き」にすると、域に入った後も、管が体じゅうに出たまま残る）。
    const float uncovered = coverBegun ? coverFrom : chunked ? 0.0f : bodyLength + 1000.0f;
    if (serpent->mode == SerpentMode::Arena && uncovered > lead + kTubeGapMeters) {
        // 見せる長さは、すぐ伸ばし、ゆっくり縮める（境の上で伸び縮みしない。伸びたまま残りもしない）。
        fluid.coverFrom = std::max(uncovered, fluid.coverFrom - kTubeShrinkSpeed * dt);
        fluid.tubeHold = kTubeHoldSeconds;
    } else {
        fluid.tubeHold = std::max(0.0f, fluid.tubeHold - dt);
        if (fluid.tube <= 0.01f)
            fluid.coverFrom = 0.0f;
    }
    fluid.tube = Approach(fluid.tube, fluid.tubeHold > 0.0f ? 1.0f : 0.0f, kTubeSeconds, dt);

    // 体のかすかな火：熱い煙を、体の面のあちこちに短く入れる。頭に近いほど多く、尾へ向かって消える（燃える頭から黒い煙の
    // 体へ、なだらかに移る）。頭の火が強まると、首の火も少し強まる。突進で横切る間は、尾まで燃える（触れると当たる体の
    // 印）。節の煙の源に火の源を並べると、体の域が受け取れる源の数を超えて、後ろの節の煙が入らなくなるので、ここから入れる。
    if (chunked && look.bodyEmber > 0.0f && look.bodyEmberHeat > 0.0f) {
        const float surge =
            serpent->mode == SerpentMode::Arena ? Clamp01(serpent->surge) * std::max(look.bodySurgeEmber, 0.0f) : 0.0f;
        const float reach = std::max(look.bodyEmberReach, 0.05f);
        const float range = std::max(std::min(bodyLength, emitLength) - lead, 0.0f);
        // 強い弾を受けた直後は、尾まで体じゅうの火が燃え上がる。
        const float struck = Clamp01(serpent->hitFlare);
        for (int slot = 0; slot < kEmberSlots; ++slot) {
            const float clock = look.state.seconds * kEmberRate + static_cast<float>(slot) / static_cast<float>(kEmberSlots);
            const uint32_t seed =
                SerpentHash::Mix(static_cast<uint32_t>(std::floor(clock)), static_cast<uint32_t>(slot) + 53u);
            // 半分の枠は首の近く、残りは体じゅう（突進の間だけ燃える）。
            const float along = SerpentHash::Unit(SerpentHash::Mix(seed, 3u)) * (slot % 2 == 0 ? 1.0f : reach);
            const float amount = std::max({1.0f - Smoothstep(along / reach), surge, struck}) * Lerp(0.6f, 1.4f, headFire) *
                                 (1.0f + std::max(look.hitFlareEmber, 0.0f) * struck);
            if (amount <= 0.01f)
                continue;
            const float arc = lead + along * range;
            const PathSample sample = At(path, arc, back);
            const float tube = SerpentBodyModels::BodyRadius(look, radius, bodyLength, arc) * skin;
            const Vec3 at = Add(sample.position, Scale(SerpentHash::Direction(seed), tube * kEmberOff));
            sender.Emit(kEmberBase + static_cast<uint64_t>(slot), at, tube * kEmberSize,
                        look.bodyEmber * kEmberStrength * amount * gate(at), Vec3{0.0f, kEmberRise, 0.0f},
                        look.bodyEmberHeat);
        }
    }

    // 体の中の稲光：熱い煙を、体のあちこちに短く入れる（雷を溜めるほど増える）。温度の高い所だけが光る。
    if (look.fluidFlashHeat > 0.0f && look.fluidFlashStrength > 0.0f) {
        const float chance = std::max(Lerp(look.lookFlashIdle, look.lookFlashCharged, Clamp01(serpent->charge)),
                                      std::clamp(look.hitFlareFlash, 0.0f, 1.0f) * Clamp01(serpent->hitFlare));
        const float range = std::min(bodyLength, emitLength);
        for (int slot = 0; slot < kFlashSlots; ++slot) {
            const float clock = look.state.seconds * std::max(look.lookFlashRate, 1.0f) * 0.5f +
                                static_cast<float>(slot) / static_cast<float>(kFlashSlots);
            const uint32_t seed = SerpentHash::Mix(static_cast<uint32_t>(std::floor(clock)), static_cast<uint32_t>(slot) + 17u);
            if (SerpentHash::Unit(seed) >= chance)
                continue;
            const float arc = SerpentHash::Unit(SerpentHash::Mix(seed, 3u)) * range * kFlashFrontShare;
            const PathSample sample = At(path, arc, back);
            // 中の実体がある時は、煙の体の面のすぐ内側に小さく置く（奥の光は濃い煙に隠れる。体の外へ出すと、黒い玉が
            // 体から離れて浮く）。
            const float tube = solid ? SerpentBodyModels::BodyRadius(look, radius, bodyLength, arc) * skin : radius;
            const Vec3 at = Add(sample.position,
                                Scale(SerpentHash::Direction(seed), solid ? tube * kSolidFlashOff : radius * 0.35f));
            sender.Emit(kFlashBase + static_cast<uint64_t>(slot), at,
                        look.fluidFlashRadius * (solid ? tube * kSolidFlashSize : radius),
                        look.fluidFlashStrength * gate(at), kStill, look.fluidFlashHeat);
        }
        // 雷が落ちる瞬間と、その後の残る光の間は、雷の出る所の煙が中から光る。
        for (size_t index = 0; index < kSerpentBoltCapacity; ++index) {
            const SerpentBolt& bolt = serpent->bolts[index];
            if (bolt.phase != SerpentBoltPhase::Strike && bolt.phase != SerpentBoltPhase::Fade)
                continue;
            // 地を走る雷の節（静かな雷）は、出る所が体ではなく地面なので、煙を光らせない（節ごとに、地面に熱い
            // 煙の玉が置かれて、光る霞になって広がる）。
            if (bolt.quiet)
                continue;
            const float fade = bolt.phase == SerpentBoltPhase::Strike
                                   ? 1.0f
                                   : 1.0f - Clamp01(bolt.phaseSeconds / std::max(bolt.phaseLength, 0.05f));
            sender.Emit(kBoltBase + static_cast<uint64_t>(index), bolt.origin, look.fluidFlashRadius * radius * 1.6f,
                        look.fluidFlashStrength * 2.0f * fade * gate(bolt.origin), kStill, look.fluidFlashHeat);
            // 落ちた瞬間に一度、雷の出る所の煙を外へ吹き飛ばす。
            if (bolt.phase == SerpentBoltPhase::Strike && bolt.phaseSeconds <= dt * 1.5f)
                sender.Burst(kBoltBurstBase + static_cast<uint64_t>(index), bolt.origin, radius * 3.0f,
                             look.fluidBoltPush);
        }
    }

    // 体から煙を噴き出させる：頭の後ろのあちこちで、そこにある煙を外へ一度強く押す（煙の角が次々に突き出して、
    // 輪郭が崩れる）。一部は、1 つの向きへでなく、まわり全部へ膨らませる（きのこ状のこぶ）。
    if (!solid && look.fluidPopInterval > 0.0f && look.fluidPopSpeed > 0.0f) {
        fluid.popClock -= dt;
        if (fluid.popClock <= 0.0f) {
            const uint32_t seed = SerpentHash::Mix(++fluid.popSerial, 53u);
            fluid.popClock = look.fluidPopInterval * Lerp(0.6f, 1.4f, SerpentHash::Unit(seed));
            const float reach = std::min(bodyLength, std::max(look.fluidPopReach, 2.0f));
            const float arc = radius * kPopClearRadii + reach * SerpentHash::Unit(SerpentHash::Mix(seed, 1u));
            const PathSample sample = At(path, arc, back);
            Vec3 normal{}, binormal{};
            Frame(sample.tangent, normal, binormal);
            const Vec3 out = around(normal, binormal, kTau * SerpentHash::Unit(SerpentHash::Mix(seed, 2u)));
            const Vec3 at = Add(sample.position, Scale(out, radius * 0.5f));
            const float speed = look.fluidPopSpeed * thick * Lerp(0.6f, 1.3f, SerpentHash::Unit(SerpentHash::Mix(seed, 3u)));
            const bool swell = SerpentHash::Unit(SerpentHash::Mix(seed, 4u)) < look.fluidPopSwell;
            // 噴き出す向きは、外へ、少し尾の方へ寝かせる（体が進んだ後ろへ、煙がなびく）。
            if (gate(at) > 0.5f)
                sender.Burst(kPopBase + fluid.popSerial % kPopSlots, at, look.fluidPopRadius * radius * (swell ? 1.5f : 1.0f),
                             swell ? speed * 0.6f : speed,
                             swell ? Vec3{} : Normalize(Add(out, Scale(sample.tangent, 0.35f)), out));
        }
    }

    // 雲海を破った所：根元の輪から、煙を置く点が外と上へ飛び出して行き、通った後に黒い煙の筋を残す（王冠の形）。煙にも
    // 流れにも速さは付けず、押しもしない（向きのある押しも、向きの無い押しも、強いと流れが残り、この後ここを通る体の煙を
    // 何秒も吹き散らす）。
    const float breach = look.state.breachSeconds;
    if (scripted && breach >= 0.0f && breach < look.fluidBreachSeconds && look.fluidBreachStrength > 0.0f) {
        const float t = breach / std::max(look.fluidBreachSeconds, 0.05f);
        const Vec3 origin = look.state.breachOrigin;
        sender.Emit(kBreachOpenId, Add(origin, Vec3{0.0f, look.fluidBreachRadius * kBreachOpenHeight, 0.0f}),
                    look.fluidBreachRadius * kBreachOpenRadius, kBreachOpenStrength, kStill, 0.0f);
        // 飛び出した道のり：始めが fluidBreachSpeed で、だんだん止まる（速さは (1 − t)² に比例）。
        const float reach = look.fluidBreachSpeed * look.fluidBreachSeconds * (1.0f - std::pow(1.0f - t, 3.0f)) / 3.0f;
        for (int k = 0; k < kBreachPoints; ++k) {
            const uint32_t seed = SerpentHash::Mix(static_cast<uint32_t>(k), 211u);
            // 点ごとに、向き・飛ぶ速さ・上がり方・太さを変える（花びらの形にそろわない、ばらばらの王冠になる）。
            const float angle =
                kTau * (static_cast<float>(k) + kBreachAngleVary * SerpentHash::Signed(SerpentHash::Mix(seed, 3u))) /
                static_cast<float>(kBreachPoints);
            const Vec3 out{std::cos(angle), 0.0f, std::sin(angle)};
            const float far = reach * Lerp(kBreachFarLow, 1.0f, SerpentHash::Unit(SerpentHash::Mix(seed, 1u)));
            const float rise = Lerp(kBreachRiseLow, kBreachRiseHigh, SerpentHash::Unit(SerpentHash::Mix(seed, 2u)));
            const float size = Lerp(kBreachSizeLow, 1.0f, SerpentHash::Unit(SerpentHash::Mix(seed, 4u)));
            const Vec3 at = Add(origin, Add(Scale(out, look.fluidBreachRadius * 0.35f + far),
                                            Vec3{0.0f, look.fluidBreachRadius * 0.25f + far * rise, 0.0f}));
            sender.Emit(kBreachBase + static_cast<uint64_t>(k), at, look.fluidBreachRadius * 0.45f * size,
                        look.fluidBreachStrength * (1.0f - t) * (1.0f - t) * presence, kStill, look.fluidHeat);
        }
    }

    fluid.sent = sender.sent;
    if (look.fluidTraceEveryFrames > 0 && ++fluid.traceFrames >= look.fluidTraceEveryFrames) {
        fluid.traceFrames = 0;
        // 描いた頭・背骨の中ほど・体の域の中心と、このフレームの tick の数・補いの時刻・フレームの秒（フレームと tick が
        // 揃わない時に、描いた大蛇がなめらかに進むかを、毎フレームの記録で確かめる）。
        const HIKARI::FrameContext& frame = HIKARI::Extend::CurrentFrame();
        const Vec3 mid = serpent->spineCount > 0 ? serpent->spine[serpent->spineCount / 2].position : serpent->headPosition;
        GameLog::InfoBounded<640>(
            "Serpent",
            "Fluid mode=%d stage=%d body=%d inStage=%d sent=%d accepted=%d core=%.2f scale=%.2f speed=%.1f "
            "chunks=%d..%d restarts=%d head=%d draw=(%.3f,%.3f,%.3f) mid=(%.3f,%.3f,%.3f) center=(%.3f,%.3f,%.3f) "
            "steps=%u alpha=%.3f dt=%.5f open=%s cover=%.1f tube=%.2f bodySpeed=%.1f",
            static_cast<int>(serpent->mode), stageOn ? 1 : 0, fluid.bodyVfx.IsValid() ? 1 : 0, headInStage ? 1 : 0,
            fluid.sent, fluid.accepted ? 1 : 0, static_cast<double>(fluid.core), static_cast<double>(fluid.radiusScale),
            static_cast<double>(serpent->speed), fluid.tracePlacedMax > 0 ? fluid.tracePlacedMin : 0,
            fluid.tracePlacedMax, fluid.traceChunkRestarts, fluid.headVfx.IsValid() ? 1 : 0,
            static_cast<double>(serpent->headPosition.x), static_cast<double>(serpent->headPosition.y),
            static_cast<double>(serpent->headPosition.z), static_cast<double>(mid.x), static_cast<double>(mid.y),
            static_cast<double>(mid.z), static_cast<double>(fluid.bodyCenter.x),
            static_cast<double>(fluid.bodyCenter.y), static_cast<double>(fluid.bodyCenter.z),
            frame.fixedStepsThisFrame, static_cast<double>(frame.fixedInterpolationAlpha), static_cast<double>(dt),
            fluid.traceOpen, static_cast<double>(fluid.coverFrom), static_cast<double>(fluid.tube),
            static_cast<double>(serpent->bodySpeed));
        fluid.traceChunkRestarts = 0;
        fluid.tracePlacedMin = 1 << 20;
        fluid.tracePlacedMax = 0;
    }
}

} // namespace Project_TD2_2
