#pragma once

#include <array>

#include "HIKARI/Game.h"
#include "HIKARI/Project/VfxTypes.h"
#include "../Player/Feedback.h"
#include "SerpentTypes.h"

namespace Project_TD2_2 {

// 胴と尾の煙の源（一節ぶん）を並べる数の上限。流体の域 1 つが受けられる源は 16 個までで、体に付いて動く域は、その
// うち 2 つを自分で使う（域ぜんたいの乱れと流れの弱め、端で煙を吸う殻）。超えた源は、知らせも無く捨てられる。
inline constexpr int kSerpentChunkCapacity = 14;

// 体の流体の煙（SerpentFluid）がフレームをまたいで持つ分。
// 吸い込みの間に、体から口へ流れ込む煙の筋の枠。
inline constexpr int kSerpentWispCapacity = 14;
// 筋 1 本：体の面の 1 点から、口の軸の回りを巻きながら口へ入る。
struct SerpentAbsorbWisp {
    // 出し直した回数（形の種）、出てからの秒、口に入るまでの秒（0 は出ていない）、次に出るまで待つ残りの秒。
    uint32_t serial = 0u;
    float age = 0.0f;
    float life = 0.0f;
    float wait = 0.0f;
    // 太さと濃さの倍率、道の揺れの位相。
    float size = 1.0f;
    float amount = 1.0f;
    float wobble = 0.0f;
    // 出た所：口から軸に沿った長さと、軸からの半径 (m)、軸に直角な 2 つの向き（出た所が e1 の側）、巻く回数。
    float along = 0.0f;
    float radius = 0.0f;
    HIKARI::GameProjectFloat3 e1{1.0f, 0.0f, 0.0f};
    HIKARI::GameProjectFloat3 e2{0.0f, 1.0f, 0.0f};
    float turns = 0.0f;
};

struct SerpentFluidState {
    HIKARI::GameProjectVfxPlaybackHandle stageVfx{};
    HIKARI::GameProjectVfxPlaybackHandle bodyVfx{};
    // 吸い込みの間の域と、口で煙を食べる源。口の位置・口から外へ向く向き・域を置いた所（大蛇が入りきった後も、残った
    // 煙が口へ流れ込むまで使う）と、入りきってからの秒。
    HIKARI::GameProjectVfxPlaybackHandle absorbVfx{};
    HIKARI::GameProjectVfxPlaybackHandle absorbMouthVfx{};
    HIKARI::GameProjectVfxPlaybackHandle absorbStreakVfx{};
    // 島の上の戦いの逆吸いで、大蛇の口へ吸い込まれる気流の筋（締めの演出と同じエフェクト）。
    HIKARI::GameProjectVfxPlaybackHandle inhaleStreakVfx{};
    // …逆吸いで、地面に沿って口へ流れ込む土ぼこりと火の粉のエフェクト。
    HIKARI::GameProjectVfxPlaybackHandle inhaleFlowVfx{};
    // ブレスの流れのエフェクトと、吐き終えてからの秒（出ている煙が消えるまで残す）。
    HIKARI::GameProjectVfxPlaybackHandle breathVfx{};
    float breathIdle = 0.0f;
    // ブレスが地面に着いた所から這う火の波のエフェクトと、それを置いている所・向き（吐き終えた後は動かさない）。
    HIKARI::GameProjectVfxPlaybackHandle breathGroundVfx{};
    HIKARI::GameProjectFloat3 breathGroundAt{};
    HIKARI::GameProjectFloat3 breathGroundFlat{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 absorbMouth{};
    HIKARI::GameProjectFloat3 absorbAxis{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 absorbCenter{};
    float absorbIdleSeconds = 0.0f;
    SerpentAbsorbWisp wisps[kSerpentWispCapacity]{};
    // 筋の道の揺れの大きさ（このフレームの項目の値）。
    float wispWobble = 0.0f;
    // 胴と尾の煙の源（頭の側から順に）と、前のフレームに置いた所（跳んだ時は、出し直す）。
    HIKARI::GameProjectVfxPlaybackHandle chunkVfx[kSerpentChunkCapacity]{};
    HIKARI::GameProjectFloat3 chunkAt[kSerpentChunkCapacity]{};
    // 頭の煙（頭のモデルの輪郭に煙を満たす、頭に付いて動く細かい域）。
    HIKARI::GameProjectVfxPlaybackHandle headVfx{};
    // 体に付いて動く域の中心（狙いの所をなめらかに追う）と、域を置いてあるか。
    HIKARI::GameProjectFloat3 bodyCenter{};
    bool bodyPlaced = false;
    // 舞台の域：大蛇が決まった道筋を離れてからの秒（煙が消えるまで残す）。
    float stageIdleSeconds = 0.0f;
    // 煙の管と流体の太さへ掛ける倍率（演出の間だけ太い）と、流体が体を覆っている間の、煙の管の体の細さ（1 で元のまま）。
    float radiusScale = 1.0f;
    // 頭から、流体が体を覆っている所までの長さ (m)。その先の体は、煙の管を元の太さで描く。
    float coverArc = 0.0f;
    // 流体が煙を入れ始められた所（頭から測った長さ m。0 は頭のすぐ後ろから）と、その手前（域の端から出た首）を煙の管で
    // 見せる割合（0〜1）。
    float coverFrom = 0.0f;
    float tube = 0.0f;
    // 首が域の端から出ていた、と最後に見てからの残りの秒（境の上で、煙の管が点いたり消えたりしない）。
    float tubeHold = 0.0f;
    // 体に付いて動く域の中心が進む速さ（ならした値）と、前のフレームの狙い。
    HIKARI::GameProjectFloat3 bodyVelocity{};
    HIKARI::GameProjectFloat3 bodyTarget{};
    // 体に付いて動く域：頭が速すぎて煙を入れられない状態が続いている秒（続いたら域を消す）。
    float bodyFastSeconds = 0.0f;
    // 体に付いて動く域を（出し直して）置いてからの秒（煙が満ちるまで、煙の管を消さない）。
    float bodyAgeSeconds = 0.0f;
    // 巻き付いた後に島の真ん中へ置く、動かない体の域（巻き付く途中から先に出し、降りて来る体の煙で満たしておく）、
    // その中心、出してからの秒、体に付いて動く域の代わりに使っているか。
    HIKARI::GameProjectVfxPlaybackHandle coilVfx{};
    HIKARI::GameProjectFloat3 coilCenter{};
    float coilAgeSeconds = 0.0f;
    bool coilActive = false;
    // 輪の壁の煙だけを受ける、島の真ん中の動かない域（巻き付く動きの間に先に出す）と、その中心。
    HIKARI::GameProjectVfxPlaybackHandle wallVfx{};
    HIKARI::GameProjectFloat3 wallCenter{};
    // 輪の壁の煙の源が輪を回った角度（ラジアン）、壁が立ち始めてからの秒、叩きつけた所の角度（割れ目はここから両側へ
    // 走る）、前のフレームの壁の立ち上がり（走る割れ目の速さを出す）。
    float wallTurn = 0.0f;
    float wallSeconds = 0.0f;
    float wallStartAngle = 0.0f;
    float wallFront = 0.0f;
    // 頭が地面に叩きつけられた時の煙：見た番号、叩きつけてからの秒（負は出していない）、地面の所。
    uint32_t slamSerial = 0u;
    float slamSeconds = -1.0f;
    HIKARI::GameProjectFloat3 slamAt{};
    // 頭への命中：見た番号、隙の間の命中からの秒（負は無し）、当たった所の頭の中心からのずれ（世界の向き）、目へ足す
    // 閃き（0〜1）。
    // 体に付いて動く域の狙いの所（頭からの長さの割合。負はまだ決めていない）。
    float anchorShare = -1.0f;
    uint32_t hitSerial = 0u;
    float hitSeconds = -1.0f;
    // 光らせている命中が、強い弾（目覚めた砲撃）か。
    bool hitStrong = false;
    HIKARI::GameProjectFloat3 hitOffset{};
    float hitGlow = 0.0f;
    float core = 1.0f;
    // 確かめの記録：節ごとの、煙を入れた割合（0〜9 の数字の並び）。
    char traceOpen[kSerpentChunkCapacity + 1]{};
    // 頭が進んだ道のり (m。煙のこぶを道のりで刻む)、次に体から煙を噴き出させるまでの秒、噴き出させた回数。
    float travel = 0.0f;
    float popClock = 0.0f;
    uint32_t popSerial = 0u;
    // この前のフレームに送った物がすべて受け付けられた。
    bool accepted = true;
    // 確かめ用：最後のフレームに送った注入の数と、記録を書いてからのフレーム。
    int sent = 0;
    int traceFrames = 0;
    // 確かめ用：記録を書いてから、胴と尾の煙の源を跳んだので出し直した数と、並べた節の数の最小・最大。
    int traceChunkRestarts = 0;
    int tracePlacedMin = 1 << 20;
    int tracePlacedMax = 0;
};

// 霧の塊の流体の煙（SerpentMistFluid）がフレームをまたいで持つ分。
struct SerpentMistFluidState {
    HIKARI::GameProjectVfxPlaybackHandle fieldVfx{};
    // 域の中心（プレイヤーをなめらかに追う）と、その進む速さ、前のフレームの狙い。
    HIKARI::GameProjectFloat3 center{};
    HIKARI::GameProjectFloat3 velocity{};
    HIKARI::GameProjectFloat3 target{};
    bool placed = false;
    // 塊がいなくなってからの秒（残った煙が消えるまで域を残す）。
    float idleSeconds = 0.0f;
    // 弾けた時の押しを出した塊の番号。
    uint32_t burstSerial[kSerpentMistCapacity]{};
    // 煙弾の玉のエフェクト（塊ごと。飛んでいる間だけ出す）と、弾けた時のエフェクトを出した塊の番号。
    HIKARI::GameProjectVfxPlaybackHandle ballVfx[kSerpentMistCapacity]{};
    uint32_t burstShown[kSerpentMistCapacity]{};
    // ブレスの地面を這う煙：煙を置く点の進み（0〜1 を回る）。
    float breathPhase = 0.0f;
    bool accepted = true;
};

// 見た目がフレームをまたいで持つ分（項目ではない）。
struct SerpentLookState {
    // 確認用の動き（previewMode）で作る大蛇の状態と、その経過秒。
    SerpentState preview{};
    float previewSeconds = 0.0f;
    bool previewStarted = false;
    // 体の模様の向きの基準（頭の所の、軸に直角な向き）。頭が向きを変えても模様がねじれないよう、フレームごとに
    // 前の向きから最小の回転で運ぶ。
    HIKARI::GameProjectFloat3 frameNormal{0.0f, 1.0f, 0.0f};
    // 目を置く時の上の向き（頭が真上・真下を向いた時に前のフレームの向きを使う）。
    HIKARI::GameProjectFloat3 eyeUp{0.0f, 1.0f, 0.0f};
    // 見た目の時間（秒。模様の流れに使う。演出の速さの変化に合わせてゲームの時間で進める）。
    float seconds = 0.0f;
    // 演出の見た目（FinalShowShape）：決まった道筋をたどり始めてからの秒（負はたどっていない）、頭が雲海を破ってからの秒
    // （負は破っていない）と破った所、体が雲海を抜けている間の最後の秒、前のフレームに頭が雲海の下にいたか。
    float scriptSeconds = -1.0f;
    float breachSeconds = -1.0f;
    HIKARI::GameProjectFloat3 breachOrigin{};
    float breachFeedSeconds = 0.0f;
    bool headBelowSea = false;
    SerpentFluidState fluid{};
    SerpentMistFluidState mistFluid{};
    // 雷が落ちた瞬間の一度きりの効果を出した雷の番号（新しい順に入れ替える輪）と、その時のカメラの揺れ。
    std::array<uint32_t, 32> boltFired{};
    size_t boltFiredNext = 0;
    Feedback::CameraShake boltShake{};
    // 島の上の戦いの手応えの揺れと、最後に揺らした手応えの番号。
    Feedback::CameraShake feelShake{};
    uint32_t feelSerial = 0;
    // コントローラーの振動の段取り（SerpentBoltEffects が衝撃で始め、SerpentStrikeFx が毎フレーム出す）。
    Feedback::RumblePulse rumble{};
    // 頭が地面に刺さった所の効果（土くれ）を出した番号。
    uint32_t slamDebrisSerial = 0;
    uint32_t coilDustSerial = 0;
    uint32_t biteBlastSerial = 0;
    uint32_t warnSerial = 0;
    // 入りの演出で吠えた時・拍 Final.Bolt の雷のうち、このフレームに落ちている物と、その太さと明るさの倍率
    // （FinalShowShape が入れ、SerpentBoltEffects が落ちた瞬間の効果を出す）。
    std::array<SerpentBolt, 6> showStrikes{};
    std::array<float, 6> showStrikeGains{};
    // 締めの吸い込み（FinalShowShape）：前のフレームの引きの強さ、引きが始まってからの秒（負は出していない）と、
    // 何度目の引きか。一斉に飛び込む筋を出してからの秒（負は出していない。SerpentFluid が気流の筋の入力 implode
    // に使う）。
    float absorbSurgeSeen = 0.0f;
    float absorbBoltSeconds = -1.0f;
    uint32_t absorbBoltRound = 0;
    float absorbImplodeTimer = -1.0f;
    size_t showStrikeCount = 0;
};

// 第三段階の黒煙の大蛇の見た目。見せるのは煙：自前のシェーダー（Data/Final/Shaders/SerpentBody.hlsl）の煙の管と、
// 体から湧き続ける流体の煙。煙の形は、背骨（SerpentState の spine）に沿って並べた中の実体（頭・体・尾のモデル）の
// 並びに合わせて置き、煙が流れても大蛇の形が崩れないようにする。モデルそのものを描くのは coreSolidBody を入れた時だけ
// （切ってあれば、頭のモデルは流体の煙を満たす輪郭に使うだけで、画面には出さない）。規則（当たり・速さ）は変えない。
struct SerpentLook : HIKARI::Component {
    HIKARI_COMPONENT(SerpentLook, "大蛇の見た目")
    NOTE("第三段階の黒煙の大蛇の体の見た目です。大きさ・速さ・攻撃は「大蛇」の部品（規則）の値で、ここは色・濃さ・"
         "模様・目・雷と霧の塊の見え方だけを決めます。")
    FIELD(bool, lookEnabled, true, "体を描く", HIKARI::Group("体の煙"))
    FIELD(HIKARI::Color3, lookSmokeColor, (HIKARI::Color3{0.009f, 0.0095f, 0.0115f}),
          "煙の色（暗いほど黒い煙。光が当たった所の明るさになる）")
    static constexpr float lookDensity = 2.2f;       // 煙の濃さ（大きいほど向こうが透けない）
    static constexpr float lookRadiusScale = 1.0f;   // 体の太さ（規則の太さに掛ける倍率。当たりは変わらない）
    static constexpr float lookErosion = 1.6f;       // 輪郭の崩れ（0 でつるりとした管。大きいほどもこもこ）
    static constexpr float lookEdgeHardness = 8.0f;  // 縁の硬さ（大きいほど縁がはっきり）
    static constexpr float lookBillowSize = 2.2f;    // 大きい模様の大きさ (体の半径に対する倍率)
    static constexpr float lookDetailSize = 1.1f;    // 細かい模様の大きさ (体の半径に対する倍率)
    static constexpr float lookDetailAmount = 0.45f; // 細かい模様で縁を削る強さ（0〜1）
    static constexpr float lookFlowSpeed = 5.0f;     // 模様が尾へ流れる速さ (m/秒)
    static constexpr float lookTwist = 0.045f;       // 体のまわりのねじれ (rad/m)
    static constexpr float lookSpin = 0.5f;          // 体のまわりを回る速さ (rad/秒)
    // 体の太さを横切る間に煙を数える回数（多いほど滑らかで重い。近くでは自動で増える）
    static constexpr int lookSteps = 16;
    static constexpr float lookFormShade = 0.9f; // 丸みの陰（0 で平ら。大きいほど、こぶの谷と太陽の反対側が暗い）
    static constexpr float lookFineShade = 0.6f; // 細かいこぶの陰（0 で付けない）

    static constexpr float lookHeadScale = 1.22f;  // 頭の太さ（体の太さに対する倍率）
    static constexpr float lookHeadLength = 1.5f;  // 頭の先の丸みの長さ (体の半径に対する倍率)
    static constexpr float lookNeckLength = 3.0f;  // 頭から体の太さへ戻る長さ (体の半径に対する倍率)
    static constexpr float lookTailLength = 26.0f; // 尾が細くなる長さ (m)
    static constexpr float lookPulse = 0.07f;      // 体の太さの脈（0 で一定）

    FIELD(bool, coreEnabled, true, "中の実体の並びで煙を置く（切ると、背骨に沿った煙の管と球だけの体になる）",
          HIKARI::Group("中の実体"),
          HIKARI::Tip("入れると、頭の煙のエフェクト・体の煙の塊・目の位置を、頭・体・尾のモデルの並びに合わせます。"
                      "モデルそのものを画面に出すのは、下の「体を、皮のあるモデルで出す」を入れた時だけです。"))
    FIELD(bool, coreSolidBody, false, "体を、皮のあるモデルで出す（切ると、頭も体もすべて煙で、モデルは出さない）",
          HIKARI::Tip("切ってある時は、頭は「頭のモデルの輪郭に煙を満たす」流体の域（下の頭の煙のエフェクト）、体と尾は"
                      "煙の管と流体の煙で見せます。目は、頭の煙のエフェクトの中の熱い煙が光ります。入れると、頭・体・"
                      "尾を皮のあるモデルで出し、頭の煙のエフェクトは出しません。"))
    FIELD(HIKARI::VfxAsset, coreHeadSmokeEffect, {},
          "頭の煙のエフェクト（SerpentHeadSmoke：頭のモデルの輪郭に煙を満たす、頭に付いて動く流体の域）")
    FIELD(float, coreHeadSmokeAmount, 1.0f, "頭の煙の量（エフェクトの入力 amount へ渡す倍率）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(HIKARI::Model, coreHeadModel, {}, "頭のモデル（SerpentHead。目も入っている。前が +Z、上が +Y、体の半幅が 1）")
    FIELD(HIKARI::Model, coreBodyFrontModel, {},
          "体のモデル：一節の前半（SerpentBodyA。前が +Z、上が +Y、体の半幅が 1）")
    FIELD(HIKARI::Model, coreBodyRearModel, {}, "体のモデル：一節の後半（SerpentBodyB。前半と交互に並べる）")
    FIELD(HIKARI::Model, coreTailModel1, {},
          "尾のモデル：付け根から 1 つ目（SerpentTail1。尾は 4 つに分けてあり、付け根から順に並べる）")
    FIELD(HIKARI::Model, coreTailModel2, {}, "尾のモデル：2 つ目（SerpentTail2）")
    FIELD(HIKARI::Model, coreTailModel3, {}, "尾のモデル：3 つ目（SerpentTail3）")
    FIELD(HIKARI::Model, coreTailModel4, {}, "尾のモデル：4 つ目（SerpentTail4。尾の先）")
    // モデルの大きさ（煙の体の半径に対する、体の半幅の倍率。頭・体・尾が一緒に変わる）
    // 煙の形と濃さは変わりません（煙は下の「煙の…の基準」の項目で決まります）。大きいほど、モデルが煙の面に近づいて、
    // 皮が煙の谷から見えます。小さいと、煙の奥の芯になります。
    static constexpr float coreModelScale = 0.65f;
    // 頭のモデルの大きさ（体と同じ倍率を 1 とした倍率。1 で、頭と体の継ぎ目が模型のまま合う）
    static constexpr float coreModelHeadScale = 1.0f;
    // 頭のモデルを前へ出す距離（煙の体の半径に対する倍率。負で後ろ）
    // 煙の頭は、頭の中心からずっと前まで伸びています（煙の鼻先は、およそ 2.0）。前へ出すほど、
    // モデルの鼻面が煙の先から出ます。体のモデルは、頭のモデルのすぐ後ろから並びます（頭の中心より前は、
    // 頭と同じ向きにまっすぐ並べます）。
    static constexpr float coreModelForward = 1.2f;
    // 体のモデルの部品を並べる間隔（部品の長さに対する倍率。1 で端と端がちょうど合う）
    // 体のモデルは曲げられないので、一節の半分ずつを道筋に沿って並べています。小さくすると部品が重なり、
    // 曲がった所の外側にできる隙間が減りますが、重なった所で皮の模様がずれます。
    static constexpr float corePieceSpacing = 0.97f;
    // 煙の頭の基準の大きさ（煙の体の半径に対する倍率。頭を包む煙の形と量が、これに比例する）
    static constexpr float coreHeadScale = 0.62f;
    static constexpr float coreHeadForward = 0.0f; // 煙の頭を前へ出す距離（煙の頭の基準の大きさに対する倍率。負で後ろ）
    // 煙の芯の太さ（煙の体の半径に対する倍率。体を包む煙の管と流体の煙が、これに比例する）
    static constexpr float coreBodyScale = 0.26f;
    static constexpr float coreNeckScale = 0.78f; // 首の所の煙の芯の太さ（煙の芯の太さに対する倍率。頭のすぐ後ろ）
    static constexpr float coreNeckLength = 5.0f; // 首から体の太さへ戻る長さ（煙の芯の半径に対する倍率）
    // 体を包む煙の管の太さ（煙の芯の半径に対する倍率。0 で管を出さない）
    // 煙の管が大蛇の肌です。大きいほど実体が煙の奥に隠れ、輪郭の崩れ（体の煙の項目）も大きく取れます。小さいと、
    // 実体を隠すために輪郭の崩れが自動で抑えられ、つるりとした管になります。
    static constexpr float coreShellScale = 3.4f;
    // 体と頭を包む煙の管の、輪郭の崩れ（体の煙の「輪郭の崩れ」の代わりに使う）
    // 大きいほどもこもこしますが、谷が深くなって煙の管が痩せ、縁が透けます。実体が出ない所までで自動で抑えられます。
    static constexpr float coreShellErosion = 0.5f;
    // 頭を包む煙の太さ（煙の頭の基準の大きさに対する倍率）
    // 小さいほど、頭のモデルの輪郭が煙からはっきり出ます。大きいと、頭が煙の塊になります。
    static constexpr float coreHeadSmoke = 1.4f;
    // 頭を包む煙の先の位置（頭の中心から前へ。煙の頭の基準の大きさに対する倍率）
    static constexpr float coreHeadSmokeForward = 3.3f;
    // 体と頭を包む煙の管の、太陽の光の受け方に掛ける倍率（小さいほど黒い）
    // 大きいと、太陽の方を向いて見た時に、煙の縁が明るく透けます（黒い煙に見えなくなる）。
    static constexpr float coreShellSun = 0.1f;
    // 体と頭を包む煙の管の、空の光の受け方に掛ける倍率（大きいほど、こぶの頂が灰色に浮く）
    static constexpr float coreShellSky = 0.25f;
    // 体と頭を包む煙の管の、雷などの光の受け方に掛ける倍率（大きいと、雷のそばの体が白く飛ぶ）
    static constexpr float coreShellLocal = 0.08f;
    // 頭のモデルのまわりの煙の管を消す長さ（目から後ろへ。煙の体の半径に対する倍率。その後ろで、だんだん濃くなる）
    // 煙の管（シェーダーの煙）は、頭のモデルに薄く掛かると、縞になって透けて見えます。
    // 頭のモデルが出ている所は煙の管を消し、頭の後ろからを厚い煙にします（頭のまわりの煙は、流体の煙が受け持ちます）。
    // 小さいほど、頭の後ろ寄りまで煙の管が掛かります。
    static constexpr float coreHeadClear = 1.9f;
    // 煙に描く目の光の強さ（「目」の項目の光の強さに掛ける倍率。0 で描かない）
    // 目そのものは、体をすべて煙で見せる時は頭の煙のエフェクトの中の熱い煙が、皮のあるモデルで出す時はモデルの材質が光
    // らせます。ここは、その上に重ねる、煙に描く細長い光です（遠くからでも目が分かる。吠えた時は強まる）。
    // 小さくすると、近くで元の目の光がよく見えます。
    static constexpr float coreEyeGlint = 0.0f;
    static constexpr float coreRoarSeconds = 1.7f; // 吠えている長さ (秒。口のまわりの煙が強まる間。口は開かない)
    static constexpr float coreCoatRate = 1.2f;    // 流体の煙：体に沿って足す煙の強さに掛ける倍率（中の実体がある時）
    // 流体の煙：煙を入れる球の半径（体を包む煙の管の半径に対する倍率）
    // 1 より少し大きくすると、体がすっぽり流体の煙に入ります。小さいと、煙が体の横に丸い玉になって付きます。
    static constexpr float coreCoatRadius = 1.0f;
    // 流体の煙：煙を入れる球の中心が背骨から離れる距離（体を包む煙の管の半径に対する倍率）
    // こぶごとに向きと距離が変わり、煙の体の輪郭がでこぼこになります。0 で、まっすぐな煙の管。
    static constexpr float coreCoatOrbit = 0.5f;
    // 流体の煙：煙を入れる点を、背の側から左右へ振る幅 (rad。3.14 で体のまわり全部)
    // 球の中心をずらす向きの幅です。小さいほど、煙が背の側へ盛り上がります。
    static constexpr float coreCoatSpread = 3.14f;
    // 流体の煙：頭から、煙が厚くなりきる所までの長さ（体の長さに対する割合）
    // 頭の近くは煙を少し薄くして首の輪郭を残し、後ろへ行くほど煙を濃く・太くして、尾は煙に溶かします。
    static constexpr float coreCoatGrow = 0.4f;
    static constexpr float coreCoatFront = 0.8f;      // 流体の煙：頭の近くの煙の強さ（厚くなりきった所に対する割合）
    static constexpr float coreCoatRearRadius = 1.2f; // 流体の煙：厚くなりきった所で、煙を入れる球の半径に掛ける倍率
    // 流体の煙：入れた煙を膨らませる勢いに掛ける倍率（小さいほど、なめらかな管になる）
    // 煙は、通り道のこぶごとに決まった向きへ押されます。体が通り過ぎる間、同じ所から膨らみ続けて、
    // 大きいこぶに育ちます。上げすぎると、煙が体から離れて流れます。
    static constexpr float coreCoatScatter = 0.8f;
    // 流体の煙：小さいこぶ（1 つおきの点）の球の半径（大きい球に対する倍率）
    // 大きい球だけだと、煙の輪郭が大きい玉の並びになります。小さい球を、別の向きへ外寄りに置いて崩します。
    static constexpr float coreKnotRadius = 0.5f;
    // 流体の煙：小さいこぶの中心が背骨から離れる距離（体を包む煙の管の半径に対する倍率）
    static constexpr float coreKnotOrbit = 0.75f;
    static constexpr float coreKnotPush = 1.5f; // 流体の煙：小さいこぶを外へ押す勢い（大きい球に対する倍率）
    // 流体の煙：入れた煙が体と一緒に進む割合（0 でその場に置いて行く。大きいほど体に沿って流れる）
    // 体は頭の通った道をたどるので、置いて行った煙の中を体が通り続けます（0 でも体は煙に包まれる）。大きくすると、
    // 曲がる所で煙がまっすぐ飛び出して、体から離れた雲になります。
    static constexpr float coreCoatCarry = 0.0f;
    // 流体の煙：頭を煙で覆う度合い（0 で頭の上と鼻筋だけ。1 で鼻先まですっぽり）
    // 0 では、目と鼻面の皮が煙の下の縁から見えます。1 では、頭が煙の塊になります。
    static constexpr float coreHeadCover = 0.0f;
    // 流体の煙：頭のまわり（頭の上と両頬）に置く煙の強さ（頭が置く煙の濃さに対する倍率）
    static constexpr float coreManeSmoke = 0.4f;
    FIELD(float, coreMouthSmoke, 0.15f,
          "流体の煙：口のまわりから漏れる煙の強さ（頭が置く煙の濃さに対する倍率。0 で出さない）",
          HIKARI::Range(0.0f, 4.0f))
    static constexpr float coreMouthRoar = 8.0f; // 流体の煙：吠えた時に、口のまわりの煙が強まる分（倍率に足す）
    NOTE("中の実体は、頭・体・尾のモデルを、背骨に沿って毎フレーム置き直す並びです（場面には置きません）。"
         "見せるのは煙で、「体を、皮のあるモデルで出す」を切ってある間は、モデルは画面に出ません：頭は、頭のモデルの"
         "輪郭に煙を満たす頭の煙のエフェクトで、目は、その中の熱い煙の光（色と強さは SerpentHeadSmoke の域の発光と、"
         "Eye Left・Eye Right の層）で見せます。入れた時だけ、皮の色・つや・凹凸と目の光が、モデルの材質と貼図"
         "（Assets/Models/Serpent）で決まります。煙の管は体と頭を包み、流体の煙は頭と体が通る所に置かれて、その場で"
         "膨らみます（体は頭の通った道をたどるので、置いた煙がそのまま体になります）。煙の形と量は「煙の…の基準」の"
         "項目で決まり、モデルの大きさを変えても変わりません。")

    FIELD(bool, fluidEnabled, true, "体を流体の煙で作る（切ると、煙の管だけになる）", HIKARI::Group("流体の煙"))
    FIELD(HIKARI::VfxAsset, fluidStageEffect, {},
          "入りの演出の舞台に置く流体の域（SerpentFluidStage。舞台の印に置いて動かさない）")
    FIELD(HIKARI::VfxAsset, fluidBodyEffect, {}, "体に付いて動く流体の域（SerpentFluidBody。追跡戦）")
    // 舞台の域の大きさ (m。資産の域と同じ値にする。頭がこの外へ出たら、体に付いて動く域へ切り替える)
    static constexpr HIKARI::Vec3 fluidStageSize = HIKARI::Vec3{90.0f, 160.0f, 112.0f};
    // 舞台の域の中心（舞台の印から。資産の域と同じ値にする）
    static constexpr HIKARI::Vec3 fluidStageCenter = HIKARI::Vec3{0.0f, 20.0f, 24.0f};
    // 体に付いて動く域の大きさ (m。資産の域と同じ値にする。域は回さず、世界の軸にそろえたまま体の尾寄りを追う)
    static constexpr HIKARI::Vec3 fluidBodySize = HIKARI::Vec3{128.0f, 64.0f, 128.0f};
    // 体に付いて動く域：中心を置く所（頭から、煙の体の長さに対するこの割合だけ後ろの、背骨の上）
    // 大きいほど域が尾の側へ寄り、尾の後ろに残る煙の余地が広がります（頭には頭の域があるので、頭の前は狭くてよい）。
    // 大きすぎると、首の煙が域の端に掛かって薄くなります。
    static constexpr float fluidBodyAnchorShare = 0.58f;
    FIELD(float, fluidBodyFocusShare, 0.36f,
          "体に付いて動く域：技で頭がプレイヤーのそばへ来ている間の、狙いの所（頭からの長さの割合。小さいほど頭の側）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("構えた首と頭のまわりを域の真ん中へ寄せます（域の端では煙を入れないので、頭が端に来ると首の煙が"
                      "切れます）。その分、尾の先は域の外へ出て、煙の管だけになります。"))
    FIELD(float, fluidBodyAnchorWindow, 64.0f,
          "体に付いて動く域：中心を置く所を、背骨のこの長さ (m) にわたってならす（体を伝う波の 1 周期ほどにする）",
          HIKARI::Range(0.0f, 200.0f),
          HIKARI::Tip("背骨の 1 点を追うと、体を伝う波のたびに域が左右へ振られ、中の煙がぜんぶ一緒に滑って乱れて見えます。"
                      "波 1 つ分の長さでならすと、域は波を打ち消してまっすぐ進みます。0 で 1 点を追います。"))
    // 体に付いて動く域：狙いの所へ寄せる速さ（秒。小さいほど速い）
    // 域が速さや向きを変えると、中の煙がぜんぶ一緒に少し滑ります（エンジンは、域の動きを 0.1 秒遅れで打ち消す）。
    // 大きいほど域がゆっくり動いて、滑りが目立ちません。大きすぎると、急に曲がった時に体が域の端へ寄ります。
    static constexpr float fluidBodyFollowSeconds = 0.6f;
    // 体に付いて動く域：狙いの進む速さをならす長さ（秒。この速さの分だけ、域を先へ進める）
    // 小さいほど、曲がった時に域がすぐ向きを変えます（煙が滑りやすい）。大きいほど、域はなめらかに動きますが、
    // 急に曲がった後しばらく、元の向きへ進み続けます。
    static constexpr float fluidBodyLeadSeconds = 0.5f;
    // 体に付いて動く域：狙いの所からこれより離れたら、追わずに空の域を出し直す (m)
    // 煙の入った域を一気に動かすと、中の煙がまるごと付いて来ます。離れすぎた時は、域を消して、
    // 空の域を狙いの所へ出します。
    static constexpr float fluidBodyRestartMeters = 60.0f;
    // 体に付いて動く域：煙を入れなくなる丸い境（域の中心から面までを 1 とした割合）
    // 資産の域の端には、煙を吸って消す丸い殻（Edge Absorb）があります。その内側の半径（0.78）より少し小さくします。
    // 大きいと、入れた煙がすぐ殻に吸われて、体の端が欠けます。
    static constexpr float fluidBodyEmitShare = 0.76f;
    // 体に付いて動く域：煙を入れなくなる境の手前、この距離で入れる煙を絞る (m)
    static constexpr float fluidEdgeFade = 6.0f;
    FIELD(float, fluidBodyArenaShare, 0.47f,
          "体に付いて動く域：島の上の戦いで外周を回る間の、狙いの所（頭からの長さの割合。体の真ん中に置くと、首も尾も"
          "域に入る）",
          HIKARI::Range(0.0f, 1.0f))
    // 体に付いて動く域：胴がこれより速い間は煙を入れない (m/秒。域が 60 m/秒より速く動くと、煙の流れが合わなくなる)
    // この速さを超えた状態が続く間は、体に付いて動く域そのものを消し、体は煙の管で見せます（逃げる所など）。
    // 遅くなると域を出し直します。域そのものも、この速さより速くは動かしません。頭の煙のエフェクト（頭に付く域）は、
    // 速さに関係なく出します。
    static constexpr float fluidBodyMaxSpeed = 58.0f;
    // 体に付いて動く域を出し直してから、煙の管を消し始めるまでの秒（その間、体は煙の管で見せる）
    // 出し直した域は空なので、すぐ管を消すと、域に煙が満ちるまで体が見えなくなります（速すぎて域を消した後や、
    // 離れすぎて出し直した後）。短いと体が一瞬消え、長いと管と煙が重なる時間が延びます。
    static constexpr float fluidBodyFillSeconds = 1.5f;
    // 舞台の域：演出が終わってから、残った煙を消して域を止めるまでの秒
    static constexpr float fluidStageLingerSeconds = 3.5f;
    static constexpr float fluidShowRadiusScale = 2.0f; // 演出の間の体の太さ（倍率。煙の管と流体の両方。当たりは無い）
    // 追跡戦の間の体の太さ（倍率。煙の管と流体の両方。当たりは変わらない）
    static constexpr float fluidChaseRadiusScale = 1.25f;
    // 流体が体を覆っている間の、中の煙の管の体の太さ（倍率。0 で体の管を見せない。頭は変えない）
    static constexpr float fluidCoreScale = 0.0f;
    FIELD(
        HIKARI::VfxAsset, fluidChunkEffect, {},
        "胴と尾の煙の源（SerpentBodyChunk：模型の一節の太さと長さの、煙の源。体をすべて煙で見せる時に使う）",
        HIKARI::Tip("指定すると、胴と尾は、この源を頭のすぐ後ろから尾の先まで背骨に沿って並べて、流体の域へ煙を入れて"
                    "作ります（頭は「頭の煙のエフェクト」）。煙の管（シェーダーの煙）の体は出しません。頭と同じ流体の煙"
                    "なので、頭・胴・尾の色と質感がそろいます。空にすると、前の作り（煙の管＋球の煙）に戻ります。"
                    "煙の量・むら・輪郭へ引き戻す強さは、エフェクトの資産で調整します。"))
    // …並べる数の上限（流体の域 1 つが受けられる源は 16 個までで、域が自分で 2 つ使う）
    // 一節の長さは、モデルの大きさ（中の実体の「モデルの大きさ」）で決まります。数が足りない長さの体は、
    // 尾を前へ寄せて短く見せます。
    static constexpr int fluidChunkCount = kSerpentChunkCapacity;
    static constexpr float fluidChunkAmount = 1.0f;   // …煙の量（エフェクトの入力 amount へ渡す倍率）
    static constexpr float fluidChunkSpacing = 0.97f; // …並べる間隔（一節の長さに対する倍率。1 で端と端がちょうど合う）
    static constexpr float fluidChunkTailTip = 0.2f;  // …尾の先の太さ（体の太さに対する倍率）
    // 体に沿って煙を入れる点の数（頭の 1 つは別。胴と尾の煙の源を使う時は使わない）
    static constexpr int fluidEmitters = 14;
    // 頭から、煙を入れる点を並べる長さの上限 (m。その先は残った煙が体になる)
    static constexpr float fluidEmitLength = 150.0f;
    static constexpr float fluidEmitRadius = 0.85f;   // 煙を入れる球の半径（体の半径に対する倍率）
    static constexpr float fluidHeadDensity = 8.0f;   // 頭が通った所に置く煙の濃さ
    static constexpr float fluidShowBodyRate = 16.0f; // 体に沿って足し続ける煙の強さ：演出（煙が長く残る域）
    // 演出の間、入れた煙を散らす勢いに掛ける倍率（噴き出し・膨らみ・後ろへの流れ・垂れ）
    // 演出の体は太いので、散らす勢いも太さに合わせて大きくなります。大きいと体が広がって薄くなり、
    // 小さいとくっきりした綱になります（0.45 で綱、1 で広く散る雲）。足し続ける強さと合わせて決めます。
    static constexpr float fluidShowScatter = 0.7f;
    static constexpr float fluidChaseBodyRate = 40.0f; // 体に沿って足し続ける煙の強さ：追跡戦（煙が早く消える域）
    // 煙を入れる点が背骨から離れる距離（体の半径に対する倍率。向きは、こぶごとに決まる）
    static constexpr float fluidOrbit = 0.7f;
    // …こぶの向きから、点ごとに左右へずらす幅 (rad。大きいほど、こぶが体のまわりへ広がる)
    static constexpr float fluidLumpSpread = 0.9f;
    static constexpr float fluidSwirlSpeed = 4.0f; // 入れた煙が体のまわりを回る速さ (m/秒)
    static constexpr float fluidPuffSpeed = 3.0f;  // 入れた煙が外へ膨らむ速さ (m/秒)
    // 入れた煙が所々で勢いよく噴き出す速さ (m/秒。もこもこした膨らみを作る)
    static constexpr float fluidGustSpeed = 9.0f;
    static constexpr float fluidGustRate = 2.5f; // …噴き出す向きが変わる速さ（回/秒）
    // 煙のこぶ 1 つの長さ (m。頭が通った道のりをこの長さで刻み、刻みごとに煙の置き方を変える)
    // 刻みごとに、煙を寄せる向き・背骨から離す距離・球の大きさ・濃さを決めます（3 つに 1 つほどは、ほとんど入れない）。
    // 後から来る点も、同じ所では同じ置き方で塗り重ねるので、体が丸い管でなく、互い違いにずれたこぶの連なりになります。
    // 小さいほど細かいこぶ。
    static constexpr float fluidLumpLength = 6.0f;
    // …こぶごとの濃さと大きさのむら（0 で一様。1 で、濃い所とほとんど無い所ができる）
    static constexpr float fluidLumps = 1.0f;
    // …こぶごとの離れる距離のむら（0 で一様。大きいほど、体の輪郭がでこぼこになる）
    static constexpr float fluidOrbitVary = 1.0f;
    static constexpr float fluidShedSpeed = 7.0f; // 入れた煙が尾の方へ流れる速さ (m/秒。所々。後ろへ筋を引く)
    static constexpr float fluidDripSpeed = 5.0f; // 入れた煙が下へ垂れる速さ (m/秒。所々。体の下に煙の幕が下がる)
    // 頭のすぐ後ろから、煙が外へ押しのけられる速さ (m/秒。0 で出さない。頭が速いほど強い)
    static constexpr float fluidBowSpeed = 16.0f;
    // …押しのけられる煙の強さ
    // 頭の後ろの 3 つの点から、こぶごとに大きさと強さを変えて出します。強いほど、頭が通った跡が丸い管でなく、
    // こぶの束になります。
    static constexpr float fluidBowStrength = 36.0f;
    // 体から煙が噴き出す間隔 (秒。0 で噴き出させない)
    // 頭の後ろの体のあちこちで、そこにある煙を外へ一度強く押します。煙の角が体から次々に突き出して、輪郭が崩れます。
    static constexpr float fluidPopInterval = 0.12f;
    static constexpr float fluidPopSpeed = 28.0f; // …噴き出す速さ (m/秒)
    static constexpr float fluidPopRadius = 1.1f; // …押す範囲の半径（体の半径に対する倍率）
    static constexpr float fluidPopReach = 60.0f; // …噴き出させる所の、頭からの長さの上限 (m)
    // …そのうち、1 つの向きへでなく、まわり全部へ膨らませる割合（0〜1。きのこ状のこぶになる）
    static constexpr float fluidPopSwell = 0.25f;
    // 雷が落ちた瞬間に、雷の出る所の煙を外へ吹き飛ばす速さ (m/秒。0 で押さない)
    static constexpr float fluidBoltPush = 0.0f;
    // 入れた煙が頭と一緒に進む割合（0 で、その場に置いて行く。大きいと体から煙がずれる）
    static constexpr float fluidCarry = 0.0f;
    static constexpr float fluidHeat = 0.1f; // 入れる煙の温度（高いほど昇る。光るのは資産の温度の境から）
    FIELD(float, fluidFlashHeat, 9.0f, "体の中の稲光：熱い煙の温度（資産の光り始める温度より上で光る。0 で出さない）",
          HIKARI::Range(0.0f, 10.0f))
    static constexpr float fluidFlashRadius = 0.7f; // 体の中の稲光：熱い煙の球の半径（体の半径に対する倍率）
    FIELD(float, fluidFlashStrength, 2.0f, "体の中の稲光：熱い煙の強さ", HIKARI::Range(0.0f, 100.0f))
    // 雲海を破った時に、根元から黒い煙が噴き出す長さ (秒。0 で出さない)
    static constexpr float fluidBreachSeconds = 1.8f;
    static constexpr float fluidBreachRadius = 12.0f;   // …噴き出す輪の半径 (m)
    static constexpr float fluidBreachStrength = 24.0f; // …噴き出す煙の強さ
    // …煙を置く点が、輪から外と上へ飛び出す速さ (m/秒。だんだん止まる。60 より下に)
    static constexpr float fluidBreachSpeed = 30.0f;
    FIELD(int, fluidTraceEveryFrames, 0, "確かめ用：このフレーム数ごとに流体の状態を記録へ書く（0 で書かない）",
          HIKARI::Range(0, 600))
    NOTE("体の主役は流体の煙です。頭と体に沿って並んだ点から黒い煙を入れ続け、入れた煙はその場に残って膨らみます"
         "（頭が通った跡が体になる）。色・濃さ・消える速さ・光る色は、流体の域の資産（SerpentFluidStage・"
         "SerpentFluidBody）で調整します。"
         "煙を強く押す値（速さの付く項目）を上げる時は少しずつ：域の流れを弱めるのは資産の drag だけで、体に付いて動く"
         "域は 0.8（SerpentFluidBody・SerpentFluidCoil）、頭の域は 1.6（SerpentHeadSmoke。頭の形を保つので強め）、"
         "舞台の域（SerpentFluidStage）は 0 です。"
         "一度付いた風は何秒も（舞台の域では演出の間ずっと）残って、後から入れた煙を体から吹き離します（煙が透けて"
         "散らばり、流すたびに形が変わる）。")

    FIELD(HIKARI::VfxAsset, fluidCoilEffect, {},
          "巻き付いた後に島の真ん中へ置く、動かない体の域（SerpentFluidCoil。空なら体に付いて動く域のまま）",
          HIKARI::Group("巻き付いた後の煙（輪の壁）"),
          HIKARI::Tip("巻き付く動き（天へ伸びる・螺旋で降りる）の間に先に出して、降りて来る体の煙で満たしておき、"
                      "輪に叩きつけた時に、体に付いて動く域と入れ替えます。域が動かないので、体の煙が滑らず、輪の壁の煙も"
                      "同じ域に入ります（域の数は増えない）。"))
    FIELD(HIKARI::Vec3, fluidCoilSize, (HIKARI::Vec3{144.0f, 48.0f, 144.0f}),
          "…域の大きさ (m。資産の域と同じ値にする。輪の半径＋数 m が入る大きさ)")
    FIELD(float, fluidCoilHeight, 18.0f, "…域の中心の高さ（島の真ん中の地面から。m）", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, fluidCoilEdgeFade, 4.0f, "…域の面の手前、この距離で入れる煙を絞る (m)", HIKARI::Range(0.5f, 20.0f))
    FIELD(bool, fluidWallEnabled, false,
          "輪の壁の煙を出す（切ると、巻き付いた後も場の周りに煙の壁を立てない。壁の当たりは残る）")
    FIELD(HIKARI::VfxAsset, fluidWallEffect, {},
          "輪の壁の煙だけを受ける、島の真ん中の動かない域（SerpentFluidWall。空なら壁の煙を出さない）",
          HIKARI::Tip("体の域は煙がすぐ消えます（体は入れ続けて形を保つ）。壁の煙はこの別の域で長く残し、輪の上を回る源が"
                      "通り直すまで消えきらないようにします。煙の残る長さは資産の densityDissipation（小さいほど長い）。"
                      "壁の煙は描画が重い（輪の上の煙の帯を、どの視線も細かく歩く。開発機で 46→34 fps）。濃く低くするほど"
                      "視線が早く止まって軽くなります。空にすると壁の煙を出しません（壁の当たりは残る）。"))
    FIELD(HIKARI::Vec3, fluidWallSize, (HIKARI::Vec3{128.0f, 20.0f, 128.0f}),
          "…域の大きさ (m。資産の域と同じ値にする。輪の直径＋揺れの幅が入る大きさ)")
    FIELD(float, fluidWallHeight, 7.0f, "…域の中心の高さ（島の真ん中の地面から。m）", HIKARI::Range(0.0f, 40.0f))
    FIELD(int, fluidWallSeeps, 12, "輪の壁：地の割れ目から煙を出す源の数（輪の上を滑って回る）", HIKARI::Range(0, 12),
          HIKARI::Tip("源は輪の上を滑りながら、通った割れ目に煙を置いて行きます（止まった源は丸い煙の玉になる）。"
                      "多いほど壁が途切れにくくなりますが、流体へ送る数が増えます（壁の域は 1 つで 32 まで）。"))
    FIELD(float, fluidWallSlideSpeed, 22.0f, "…源が輪の上を滑る速さ (m/秒。隣どうし逆向き)", HIKARI::Range(2.0f, 50.0f))
    FIELD(float, fluidWallSeepRadius, 1.8f, "…源の大きさ（半径 m）", HIKARI::Range(0.3f, 8.0f))
    FIELD(float, fluidWallDensity, 7.0f, "…置いて行く煙の濃さ", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, fluidWallRiseSpeed, 1.5f, "…煙が割れ目から昇る速さ (m/秒)", HIKARI::Range(0.0f, 12.0f))
    FIELD(float, fluidWallHeat, 0.15f, "…煙の温度（高いほど昇る）", HIKARI::Range(0.0f, 4.0f))
    FIELD(float, fluidWallWander, 0.6f, "…源が輪から内外へ揺れる幅 (m)", HIKARI::Range(0.0f, 6.0f))
    FIELD(float, fluidWallGlowShare, 0.5f, "…割れ目の光：源のうち、熱い細い煙も出す割合（0 で光らない）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("熱い煙は、資産の温度の境（SerpentFluidCoil の emissionTemperature）を超えた所だけ、雷の色に光り"
                      "ます。地面すれすれに細く入れるので、割れ目の奥が光って見えます。"))
    FIELD(float, fluidWallGlowRadius, 0.7f, "…割れ目の光の太さ（半径 m）", HIKARI::Range(0.1f, 3.0f))
    FIELD(float, fluidWallGlowHeat, 4.0f, "…割れ目の光の温度", HIKARI::Range(0.0f, 12.0f))
    FIELD(float, fluidWallGlowDensity, 1.2f, "…割れ目の光の煙の濃さ", HIKARI::Range(0.0f, 10.0f))
    FIELD(int, fluidWallRunners, 2, "輪に叩きつけた時、叩きつけた所から輪に沿って両側へ走る割れ目の、片側の数",
          HIKARI::Range(0, 3),
          HIKARI::Tip("割れ目は、壁が立ち上がる間（規則の coilWallRiseSeconds）に輪を半周ずつ走り、反対側で出会います。"
                      "割れ目が通った所から壁の煙が出始めます。片側の数を増やすと、輪から内外へずらして並べ、壁が厚く"
                      "なります。"))
    FIELD(float, fluidWallRunRadius, 3.0f, "…走る割れ目から噴き上がる煙の大きさ（半径 m）", HIKARI::Range(0.5f, 12.0f))
    FIELD(float, fluidWallRunRise, 7.0f, "…噴き上がる速さ (m/秒)", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, fluidWallRunDensity, 3.0f, "…噴き上がる煙の濃さ", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, fluidWallRunSpread, 1.6f, "…片側に 2 つ以上ある時の、輪から内外へずらす幅 (m)",
          HIKARI::Range(0.0f, 6.0f))
    FIELD(float, fluidWallDrain, 80.0f, "輪の内側へ漂って来た壁の煙を消す強さ（島の真ん中での 1 秒あたりの率。0 で消さない）",
          HIKARI::Range(0.0f, 200.0f),
          HIKARI::Tip("島の真ん中を中心に、輪の少し外まで届く球で、壁の域の煙だけを消します（地の霧は消さない）。真ん中から"
                      "二乗で弱まるので、輪の上の壁はほとんど削りません。島の上に薄い煙が広がると、描画が重なった域を"
                      "細かく歩き続けて重くなるので、内側を空けておきます。下げると、壁の内側がぼやけて島の上が煙ります。"))
    FIELD(float, fluidWallDrainEdge, 2.0f, "…消す球の端（輪から外へ m。負なら輪の内側で止まる）",
          HIKARI::Range(-30.0f, 30.0f))
    FIELD(float, fluidSlamSeconds, 0.8f, "噛みつきが地面に刺さった時：煙が地を這って四方へ広がる秒（0 で出さない）",
          HIKARI::Range(0.0f, 3.0f),
          HIKARI::Tip("刺さった所の真下の地面から、煙の源が輪になって外へ滑り、通った所に煙を置いて行きます（煙は地面より"
                      "下へ行けないので、地を這って広がる）。真ん中では、体積の湧き出しが煙を外へ押し出します。体の煙と"
                      "同じ域に入れます（域は増えない）。"))
    FIELD(int, fluidSlamPoints, 6, "…外へ滑る源の数", HIKARI::Range(0, 8))
    FIELD(float, fluidSlamReach, 9.0f, "…源が滑って行く距離 (m)", HIKARI::Range(1.0f, 30.0f))
    FIELD(float, fluidSlamRadius, 1.2f, "…源の大きさ（半径 m）", HIKARI::Range(0.3f, 6.0f))
    FIELD(float, fluidSlamDensity, 1.2f, "…置いて行く煙の濃さ", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, fluidSlamSwell, 6.0f, "…真ん中の湧き出しの速さ (m/秒。0 で押し出さない)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, fluidSlamFogPush, 8.0f, "…地の霧を押しのける速さ (m/秒。1 度だけ。0 で押さない)",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, fluidSlamFogRadius, 10.0f, "…地の霧を押しのける球の半径 (m)", HIKARI::Range(1.0f, 40.0f))
    FIELD(float, headFireFuel, 60.0f, "頭の火：1 秒に入れる燃料の濃さ（火の強さが 1 の時の、口の中の 1 点。0 で火を出さない）",
          HIKARI::Range(0.0f, 400.0f), HIKARI::Group("頭の火"),
          HIKARI::Tip("頭の煙の資産（SerpentHeadSmoke）の域の燃焼が、入れた燃料を炎と煤の煙にします（炎の色・燃える速さ・"
                      "昇り方は資産の域の項目）。火の強さは規則が決めます：外周を回る間は弱く、技の予備の間に強まり、"
                      "出し切った後と崩れている間は弱まります。"))
    FIELD(float, headFireShell, 1.0f,
          "…頭の輪郭に沿って燃える火の量（資産の Head Fire の源へ渡す倍率。火の強さを掛ける。0 で頭の輪郭は燃えない）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, headFireSpread, 0.44f,
          "…ふだんの火の広がり（資産の Head Fire の源の、形の填充の割合。頭の形の箱の後ろの端から前へ。頭そのものは "
          "0.40〜0.62 の間にあり、目は 0.55 あたり）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, headFireSpreadMax, 0.48f,
          "…火がいちばん強い時の広がり（同じ割合。目より後ろで止める：顔は黒い煙のまま残し、目の光を立たせる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, headFireLipFrom, 0.6f,
          "…口の線から火が漏れ始める火の強さ（これより弱い間は、口は燃えない。技の予備で漏れ始め、出す時に噴き出す）",
          HIKARI::Range(0.0f, 0.99f))
    FIELD(float, headFireLipRadius, 0.5f, "…口の線の火の球の大きさ（頭の上の火の球に対する割合。小さいほど細い炎になる）",
          HIKARI::Range(0.1f, 2.0f))
    FIELD(float, bodyEmber, 0.15f,
          "体のかすかな火：首のすぐ後ろの火の量（倍率。熱い煙を、体の面のあちこちに短く入れる。0 で体は燃えない）",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, bodyEmberReach, 0.18f,
          "…火が消える所（頭のすぐ後ろを 0、尾の先を 1 とした割合。頭から離れるほど弱まり、ここで消える）",
          HIKARI::Range(0.05f, 2.0f))
    FIELD(float, bodyEmberHeat, 2.6f, "…その熱い煙の温度（体の煙の資産の、光り始める温度より上で光る。0 で出さない）",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, headFireHeat, 2.0f, "…燃料の温度（資産の域の、燃え始める温度より上にする）", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, headFireRadius, 0.4f, "…燃料を入れる球の半径（頭の大きさに対する倍率）", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, headFireRise, 5.0f, "…上へ吹き出す速さ (m/秒)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, headFireJet, 11.0f, "…口の火が、見る向きへ噴き出す速さ (m/秒。火の強さを掛ける)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, headFireCrest, 0.75f, "…頭の上の火の強さ（口の中の火に対する割合。弱い火の時も半分は残る）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, headFireShow, 0.4f, "…入りの演出と追跡戦の間の火の強さ（0〜1。吠えた時は 1 まで上がる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, headEyeIdle, 1.0f,
          "燃える目（資産 SerpentHeadSmoke の Eye の源）：ふだんの熱い煙の量（エフェクトの入力 eyes へ渡す倍率）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, headEyeFlare, 0.6f, "…火の強さが 1 の時に足す量（技のための間に、目が燃え上がる）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, headWindupFuel, 1.5f,
          "予備の間（噛みつき・突進の構え、咆哮の前）：頭の火の燃料を、ふだんの上限からさらに増やす割合（よける合図。0 で増やさない）",
          HIKARI::Range(0.0f, 6.0f))
    FIELD(float, headWindupShell, 1.2f, "…頭の輪郭から燃える火を増やす割合", HIKARI::Range(0.0f, 6.0f))
    FIELD(float, headWindupSpread, 0.85f, "…火が頭を覆う広さ（0〜1。予備の間は、顔の方まで燃え広がる）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, headWindupEyes, 1.2f, "…燃える目に足す量", HIKARI::Range(0.0f, 6.0f))
    FIELD(float, exposedHeadSmoke, 0.7f, "隙の間：頭を包む煙の量（倍率。小さいほど、目と頭の中の光が見える）",
          HIKARI::Range(0.0f, 1.0f), HIKARI::Group("隙と命中の見せ方"),
          HIKARI::Tip("隙＝頭への命中が満額で効き、崩れの数えに入る間（噛みつきが刺さってもがく間・崩れ・ブレスを吐き"
                      "終えた後・逆吸い）。隙の外の命中は、煙に吸われた手応えにします（小さく押すだけ）。"))
    FIELD(float, exposedEyeGain, 0.5f, "…目が強く光る分（倍率に足す）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, exposedCoreHeat, 6.0f,
          "…頭の中に灯る熱い煙の温度（頭の煙の資産の、光り始める温度より上で光る。0 で灯さない）",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, exposedCoreStrength, 4.0f, "…その煙の強さ", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, exposedCoreRadius, 0.3f, "…その球の半径（頭の大きさに対する倍率）", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, hitBurstRadius, 0.9f, "隙の間の命中：当たった所で光る範囲の半径（頭の大きさに対する倍率。煙は押さない）",
          HIKARI::Range(0.1f, 4.0f))
    FIELD(float, hitFlashHeat, 12.0f, "…当たった所で光る熱い煙の温度（0 で光らせない）", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, hitFlashStrength, 18.0f, "…その煙の強さ", HIKARI::Range(0.0f, 400.0f))
    FIELD(float, hitFlashSeconds, 0.22f, "…光っている秒", HIKARI::Range(0.02f, 2.0f))
    FIELD(float, hitFlashJet, 0.0f,
          "…炎が当たった所から外へ噴き出す速さ (m/秒。0 は噴き出さない：頭の煙の域に外向きの流れが入り、頭の煙が散る)",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, strongHitRadius, 1.7f,
          "強い弾（目覚めた砲撃）の命中：炎の球の倍率（隙の間の命中の値に掛ける。隙の外でも出る）",
          HIKARI::Range(0.1f, 6.0f))
    FIELD(float, strongHitFlashScale, 0.0f,
          "…頭の中から噴き出す橙の炎の量の倍率（隙の間の命中の煙の強さに掛ける。0 で噴かせない：プレイヤーの青緑の爆発と"
          "混ざらない）",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, strongHitFlashHeat, 5.0f, "…その炎の温度（高すぎると白く飛ぶ）", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, strongHitFlashSeconds, 0.4f, "…炎が噴き出している秒", HIKARI::Range(0.02f, 2.0f))
    FIELD(float, hitFlareEmber, 5.0f, "…強い弾を受けた直後、体のかすかな火が燃え上がる倍率（足す分。尾まで体じゅうが燃える）",
          HIKARI::Range(0.0f, 40.0f))
    FIELD(float, hitFlareFlash, 0.9f, "…その間、体の中の稲光が出る割合（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, hitEyeGain, 0.8f, "…目が強く光る分（倍率に足す。光っている秒で戻る）", HIKARI::Range(0.0f, 8.0f))
    FIELD(HIKARI::VfxAsset, slamDebrisEffect, {},
          "噛みつきが地面に刺さった時：刺さった所に 1 度出す効果（土くれ・砂の輪。空なら出さない）")
    FIELD(float, slamDebrisScale, 4.0f, "…その効果の大きさ（倍率）", HIKARI::Range(0.1f, 20.0f))
    FIELD(HIKARI::VfxAsset, coilDustEffect, {},
          "島に巻き付く演出で、体が叩きつけられた時：落ちた所に出す大きな土煙（SerpentCoilDust。空なら出さない）")
    FIELD(float, coilDustScale, 1.0f, "…その大きさ（倍率）", HIKARI::Range(0.1f, 6.0f))
    FIELD(HIKARI::VfxAsset, biteShockEffect, {},
          "頭を叩きつけた時：叩きつけた所に 1 度出す、衝撃の輪のエフェクト（SerpentSlamShock。画面のゆがみだけ。空なら出さない）")
    FIELD(float, biteShockScale, 1.0f, "…その大きさ（倍率）", HIKARI::Range(0.1f, 10.0f))
    FIELD(HIKARI::VfxAsset, boltWarnEffect, {},
          "落雷の前触れ：落ちる所の地面に 1 度出す、明滅するエフェクト（SerpentBoltWarn。空なら出さない）")
    FIELD(float, boltWarnScale, 1.0f, "…その大きさ（倍率）", HIKARI::Range(0.1f, 10.0f))
    FIELD(HIKARI::PostProfile, roarBlurProfile, {},
          "吠えた時の全画面の効果のプロファイル（FlightSpeed。頭から外へ画面が流れる。空なら出さない。島の上の戦いだけ）")
    FIELD(float, roarBlurStrength, 0.9f, "…強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, roarBlurSeconds, 1.2f, "…出ている秒（吠えた瞬間に強く、後ろで薄れる）", HIKARI::Range(0.1f, 5.0f))
    FIELD(float, roarBlurSharpRadius, 0.07f, "…頭のまわりの、流れない半径（画面の高さを 1）", HIKARI::Range(0.0f, 1.5f))
    FIELD(float, roarBlurFullRadius, 0.55f, "…流れが全部掛かる半径（頭から）", HIKARI::Range(0.01f, 2.0f))
    FIELD(float, roarBlurLength, 0.14f, "…ぼかしの長さ（頭までの距離に対する割合）", HIKARI::Range(0.0f, 0.3f))
    FIELD(float, roarBlurStreaks, 0.08f, "…流れる筋の明るさ（0 で筋を出さない）", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, rushBlurStrength, 0.45f,
          "突きの間（飛びかかり・突進）の全画面の効果の強さ（同じプロファイルを、頭を中心にして出す。0 で出さない）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, rushBlurSharpRadius, 0.14f, "…頭のまわりの、流れない半径（画面の高さを 1）", HIKARI::Range(0.0f, 1.5f))
    FIELD(float, rushBlurFullRadius, 0.7f, "…流れが全部掛かる半径（頭から）", HIKARI::Range(0.01f, 2.0f))
    FIELD(float, rushBlurLength, 0.1f, "…ぼかしの長さ（頭までの距離に対する割合）", HIKARI::Range(0.0f, 0.3f))
    FIELD(float, rushBlurStreaks, 0.2f, "…流れる筋の明るさ（速さの線。0 で筋を出さない）", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, fluidHurtAmount, 0.75f, "弱った時：HP が空の時の、体の煙の量（倍率。HP に合わせて 1 から下がる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fluidHurtHoles, 0.45f, "弱った時：HP が空の時に、煙の薄い穴になる節の割合", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("HP が減るほど、決まった節から順に穴になります（どの節かは毎回同じ）。"))
    FIELD(float, fluidHurtHoleAmount, 0.2f, "…穴になった節の煙の量（倍率）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookEyeHurt, 0.3f, "弱った時：HP が空の時の目の明るさ（倍率。HP に合わせて 1 から下がる）",
          HIKARI::Range(0.0f, 1.0f))
    NOTE("巻き付いた後は、体の煙を島の真ん中に置いた動かない域（SerpentFluidCoil）で作ります。輪の壁の煙は、別の動かない"
         "域（SerpentFluidWall。煙が長く残る）に入れます。叩きつけた所から輪に沿って割れ目が両側へ走り、通った所から"
         "壁の煙が輪の下の地の割れ目から滲み出て昇ります（源は輪の上を滑って回る）。壁の当たり・押し返しは規則の部品"
         "（Serpent の「島の上の戦いの後半（巻き付き）」）で決まり、ここは見た目だけです。島の上の戦いでは、HP が減るほど"
         "体の煙が薄く、穴が空き、目が暗くなります。")

    FIELD(HIKARI::VfxAsset, fluidAbsorbEffect, {},
          "吸い込みの間の流体の域（SerpentAbsorbField。ひょうたんの口と体を入れて、動かさない）",
          HIKARI::Group("吸い込みの煙"))
    // …域の大きさ (m。資産の域と同じ値にする。体のうち、この中にある所へ煙を入れる)
    static constexpr HIKARI::Vec3 fluidAbsorbSize = HIKARI::Vec3{128.0f, 80.0f, 128.0f};
    FIELD(HIKARI::VfxAsset, fluidAbsorbMouthEffect, {},
          "口で煙を食べる源（SerpentAbsorbMouth。口の位置に、口の向きで置く）")
    static constexpr float fluidAbsorbMouthScale = 3.0f; // …源の大きさ（資産の形に掛ける倍率。口の大きさに合わせる）
    FIELD(HIKARI::VfxAsset, fluidAbsorbStreakEffect, {},
          "口へ吸い込まれる気流の筋（SerpentAbsorbStreaks。口の位置に置く。吸い込まれている間だけ出す）")
    static constexpr float fluidAbsorbStreakHold = 0.45f; // …こらえている間の筋の量（エフェクトの入力 power）
    static constexpr float fluidAbsorbStreakSurge = 3.0f; // …一気に引かれている間の筋の量（エフェクトの入力 power）
    // 頭まで入りきった後、域を残す秒（残った煙が口へ流れ込み、消えるまで）
    static constexpr float fluidAbsorbLingerSeconds = 3.0f;
    static constexpr float fluidAbsorbChunkAmount = 1.0f; // 吸い込みの間、胴と尾の煙の源の量へ掛ける倍率
    // …口からこの長さより近い節は、近いほど煙を減らす (m。口へ向かって、煙の体を細く絞る)
    static constexpr float fluidAbsorbNeckMeters = 26.0f;
    static constexpr float fluidAbsorbNeckAmount = 0.15f; // …口のすぐ前の節の煙の量（倍率）
    // 一気に引かれている間に、口の吸い込み・引き・煙の筋を強める倍率（こらえている間は 0.55 倍）
    static constexpr float fluidAbsorbSurgePower = 2.1f;
    FIELD(float, fluidAbsorbSinkSpeed, 50.0f,
          "口が空気を吸い込む速さ (m/秒。口のまわりの煙が、口へ流れ込む。0 で吸わない)", HIKARI::Range(0.0f, 200.0f))
    static constexpr float fluidAbsorbSinkRadius = 8.0f; // …吸い込む球の半径 (m)
    FIELD(float, fluidAbsorbPull, 42.0f, "口の前の煙を、口へ引く強さ (m/秒²。口から遠いほど弱い。0 で引かない)",
          HIKARI::Range(0.0f, 300.0f))
    static constexpr float fluidAbsorbPullReach = 40.0f; // …引く範囲の、口からの長さ (m)
    FIELD(float, fluidAbsorbSwirl, 34.0f, "口の前の煙を、口の軸の回りに回す強さ (m/秒²。0 で回さない)",
          HIKARI::Range(0.0f, 300.0f))
    static constexpr float fluidAbsorbSwirlRadius = 9.0f; // …回す輪の半径 (m)
    static constexpr int fluidAbsorbWisps = 12;           // 体から口へ流れ込む煙の筋の数
    // …筋の煙の濃さ（1 秒に足す濃さ。筋ごとに 0.5〜1.3 倍に変わり、道の途中でも濃淡が付く。濃すぎると、黒い管に見える）
    static constexpr float fluidAbsorbWispStrength = 260.0f;
    // …筋の太さ（半径 m。筋ごとに 0.6〜1.4 倍に変わり、口へ近づくほど細くなる）
    static constexpr float fluidAbsorbWispRadius = 2.2f;
    static constexpr float fluidAbsorbWispSeconds = 1.7f; // …体を離れてから口に入るまでの秒（筋ごとに前後する）
    static constexpr float fluidAbsorbWispTurns = 2.4f;   // …口に入るまでに、口の軸の回りを回る回数
    // …筋が出る所：体のうち、尾の先（口の側）からこの長さまで (m。遠い所から出すと、筋が長く薄くなる)
    static constexpr float fluidAbsorbWispReach = 55.0f;
    static constexpr float fluidAbsorbWispWobble = 0.3f; // …筋の道の揺れ（軸からの半径に対する割合。0 でなめらかな渦）
    // …筋が、まわりの空気を連れて行く割合（筋の進む速さに対して。0 で連れて行かない）
    static constexpr float fluidAbsorbWispCarry = 0.6f;
    // 引きが始まった時に、遠くから口へ一斉に飛び込む筋（気流の筋のエフェクトの入力 implode）を出す長さ (秒。0
    // で出さない)
    // 資産 SerpentAbsorbStreaks の層 Implode Dark／Implode Pale が、この間だけ出る（入力 implode × 層の出る数）。
    // 長くすると筋の殻が厚くなり、二重に見える。出る所・速さは層で調整する。
    static constexpr float fluidAbsorbImplodeSeconds = 0.06f;
    static constexpr float fluidAbsorbImplodeAmount = 1.0f; // …その間の入力 implode の値（飛び込む筋の数の倍率）
    NOTE("締めの演出で、大蛇がひょうたんへ吸い込まれる間の煙です。体の煙の源は、口へ続く渦の道を体と一緒に滑り、"
         "口では「口で煙を食べる源」が実際に煙を消します。煙を力で遠くから運ぶことはしません：口の吸い込み・引き・"
         "回しは、口の近くの煙の流れを見せるための物で、強くしすぎると煙が域の外へ飛びます。体から離れた所の流れは、"
         "煙の筋（体の面から口へ、巻きながら飛ぶ煙の点）で見せます。色・濃さ・消える速さは、域の資産"
         "（SerpentAbsorbField）で調整します。")

    FIELD(float, fluidInhaleStreakPower, 1.6f,
          "島の上の戦いの逆吸い：大蛇の口へ吸い込まれる気流の筋の量（吸い込みの強さに掛ける。エフェクトの入力 power）",
          HIKARI::Range(0.0f, 8.0f), HIKARI::Group("逆吸いの煙"),
          HIKARI::Tip("エフェクトは締めの演出と同じ fluidAbsorbStreakEffect（SerpentAbsorbStreaks）を、大蛇の口に、口から"
                      "プレイヤーへ向く向きで置きます。0 で出さない。"))
    FIELD(HIKARI::VfxAsset, inhaleFlowEffect, {},
          "…地面に沿って口へ流れ込む、土ぼこり・黒い煙・火の粉のエフェクト（続くもの。入力 power。口に置き、局所の +Z を、"
          "口から吸い込まれる側の地面へ向ける。これがあれば、気流の筋のエフェクトは出さない：筋は描いた線に見える）")
    FIELD(float, inhaleFlowReach, 40.0f, "…そのエフェクトを向ける地面の点の、口からの水平の距離 (m)",
          HIKARI::Range(4.0f, 80.0f))
    FIELD(float, fluidInhalePull, 30.0f,
          "…口の前の地の霧と輪の壁の煙を、口へ引く強さ (m/秒²。口から遠いほど弱い。0 で引かない)",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(float, fluidInhalePullReach, 24.0f, "…引く範囲の、口からの長さ (m)", HIKARI::Range(2.0f, 80.0f))
    FIELD(float, fluidInhaleSinkSpeed, 18.0f, "…口が地の霧を吸い込む速さ (m/秒。口のまわりの霧が口へ流れ込んで消える)",
          HIKARI::Range(0.0f, 120.0f))
    FIELD(float, fluidInhaleSinkRadius, 4.0f, "…吸い込む球の半径 (m)", HIKARI::Range(0.5f, 20.0f))
    NOTE("逆吸いの間、大蛇の口は地の霧（場の霧の域）と輪の壁の煙だけを引き、体の煙は引きません（頭の煙が崩れない）。"
         "プレイヤーのまわりから口へ飛ぶ霧の玉は、規則の部品の reversePuffSeconds で出ます。")

    // 引くたびに、体からひょうたんの口へ走る雷の数（0 で出さない）
    // 捕まえる所と、引き（Serpent.absorbYanks）が始まるたびに出る。口で放電が弾け、落ちた瞬間の効果（boltStrikeEffect）
    // が口と体の上に出る。
    static constexpr int absorbBoltCount = 4;
    static constexpr float absorbBoltNear = 14.0f;    // …いちばん近い雷が出る所（体の、口の側の端からの長さ m）
    static constexpr float absorbBoltFar = 70.0f;     // …いちばん遠い雷が出る所（体の、口の側の端からの長さ m）
    static constexpr float absorbBoltGain = 1.2f;     // …雷の太さと明るさ（雷に対する倍率）
    static constexpr float absorbBoltBurst = 6.0f;    // …口で弾ける放電の大きさ (m)
    static constexpr float absorbBoltStagger = 0.05f; // …1 本ごとの遅れ (秒)
    // 引きが始まったと見る、引きの強さ（Serpent の absorbSurge。0〜1）
    static constexpr float absorbBoltTrigger = 0.12f;
    FIELD(HIKARI::Color3, lookEyeColor, (HIKARI::Color3{1.0f, 0.3f, 0.05f}), "目の光の色", HIKARI::Group("目"))
    static constexpr float lookEyeIntensity = 8.0f; // 目の光の強さ（画面の白が 1。0 で目を出さない）
    static constexpr float lookEyeSize = 0.075f;    // 目の細い方の大きさ (頭の半径に対する倍率)
    static constexpr float lookEyeStretch = 4.2f;   // 目の細長さ（長い方 ÷ 細い方）
    static constexpr float lookEyeSlant = 0.85f;    // 目のつり上がり（0 で水平。大きいほど外側が上がる）
    static constexpr float lookEyeForward = 0.35f;  // 目の位置：頭の中心から前へ (頭の半径に対する倍率)
    static constexpr float lookEyeSide = 0.42f;     // 目の位置：左右へ (頭の半径に対する倍率)
    static constexpr float lookEyeHeight = 0.3f;    // 目の位置：上へ (頭の半径に対する倍率)
    static constexpr float lookEyeSocket = 0.7f;    // 目の窪みの広がり（大きいほど、斜めからも目が見える）
    static constexpr float lookEyeRoar = 1.3f;      // 吠えた時に目が強く光る分（倍率に足す）
    FIELD(float, lookEyeGlare, 2.5f, "にらんだ時（入りの演出の終わり、演出の拍 Final.Glare）に目が強く光る分（倍率に足す）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, lookEyeGlareSeconds, 1.4f, "…強く光ったままの秒（この後 0.8 秒で戻る）", HIKARI::Range(0.0f, 10.0f))

    FIELD(HIKARI::Color3, lookGlowColor, (HIKARI::Color3{0.5f, 0.68f, 1.0f}), "体の中の光（雷）の色",
          HIKARI::Group("体の中の雷"))
    static constexpr float lookGlowIntensity = 5.0f; // 体の中の光の強さ（画面の白が 1）
    static constexpr float lookFlashIdle = 0.05f;    // 溜めていない時に閃く割合（0〜1）
    static constexpr float lookFlashCharged = 0.7f;  // 雷を溜めきった時に閃く割合（0〜1）
    static constexpr float lookFlashRate = 14.0f;    // またたく速さ（回/秒）
    static constexpr float lookGlowSpacing = 9.0f;   // 閃く所の間隔 (m)
    static constexpr float lookGlowSpeed = 0.6f;     // 閃く所が頭へ走る速さ（間隔/秒）

    static constexpr float lookSunScale = 1.5f;   // 太陽の光の受け方（倍率）
    static constexpr float lookSkyScale = 0.8f;   // 空の光の受け方（倍率）
    static constexpr float lookShadow = 3.0f;     // 自分の影の濃さ（大きいほど太陽の反対側が暗い）
    static constexpr float lookLocalLight = 1.0f; // 雷などの光の受け方（倍率）
    // 場の霧の掛かり方（0 で掛けない。1 で他の物と同じ。小さいほど遠くでも黒く見える）
    static constexpr float lookFogAmount = 0.0f;
    static constexpr float lookSeaHeight = 3345.0f; // これより下の体を見せない高さ (m。雲海の面)
    static constexpr float lookSeaFade = 20.0f;     // 見せない高さの上で薄れていく幅 (m)
    // 追跡戦：カメラからこの距離より近い煙を薄くする (m。0 で掛けない)
    // 体のそばを飛ぶ時に、黒い煙が画面を塞がないようにする。この距離で元の濃さ、その 1/4 より近くは見えない。
    // 入りの演出の間（頭に寄る画がある）は掛けない。
    static constexpr float lookChaseNearFade = 18.0f;

    FIELD(HIKARI::Color3, mistColor, (HIKARI::Color3{0.035f, 0.035f, 0.045f}), "霧の塊の色（黒い霧）",
          HIKARI::Group("吐き出す霧の塊"))
    static constexpr float mistDensity = 2.4f;     // 霧の塊の濃さ
    static constexpr float mistRadiusScale = 1.0f; // 霧の塊の太さ（規則の半径に掛ける倍率。当たりは変わらない）
    static constexpr float mistTrail = 3.2f;       // 霧の塊が後ろへ引く尾の長さ (半径に対する倍率)
    FIELD(HIKARI::Color3, mistGlowColor, (HIKARI::Color3{0.5f, 0.32f, 1.0f}), "霧の塊の中の光の色")
    static constexpr float mistGlowIntensity = 1.2f; // 霧の塊の中の光の強さ（画面の白が 1。0 で出さない）
    static constexpr float mistBurstSeconds = 0.35f; // 当たって弾ける時に広がって消える長さ (秒)
    static constexpr float mistFadeSeconds = 0.6f;   // 当たらずに薄れて消える長さ (秒)
    FIELD(HIKARI::VfxAsset, mistFieldEffect, {},
          "霧の塊を流体の煙で見せる域（SerpentMistField：プレイヤーに付いて動く。空なら、煙の管の塊だけで見せる）",
          HIKARI::Tip("域の中に入った霧の塊は、尾を引く黒い流体の煙の玉になります（域の外では、今までの煙の管の塊）。"
                      "域は場の霧と同じ通り道で受けるので、吸い込むと、塊の煙が本当にひょうたんの口へ流れます。"
                      "煙の色・濃さ・消える速さ・中の光の色は、域の資産で調整します。"))
    // …域の大きさ (m。資産の域の大きさと同じにする)
    static constexpr HIKARI::Vec3 mistFieldSize = HIKARI::Vec3{64.0f, 40.0f, 64.0f};
    static constexpr float mistFieldAhead = 0.35f;  // …域の中心を、プレイヤーの進む先へ寄せる秒（速さ × この秒だけ前）
    static constexpr float mistFieldEdge = 8.0f;    // …面からこの距離の内側で、流体の煙へ切り替える (m)
    static constexpr float mistFluidRadius = 0.9f;  // …煙を入れる球の半径（塊の半径に対する倍率）
    static constexpr float mistFluidDensity = 9.0f; // …塊が通った所に置く煙の濃さ
    FIELD(float, mistFluidCore, 0.4f, "…中の光る芯の半径（塊の半径に対する倍率。0 で出さない）",
          HIKARI::Range(0.0f, 1.0f))
    static constexpr float mistFluidCoreHeat = 5.0f;   // …芯の温度（域の資産の光り始める温度より上で光る）
    static constexpr float mistFluidBurstPush = 16.0f; // …当たって弾けた時に、煙を外へ押す速さ (m/秒)
    FIELD(HIKARI::VfxAsset, mistBallEffect, {},
          "島の上の戦いの煙弾：飛んでいる玉に付けるエフェクト（火を包んだ玉。続くもの。空なら、煙の管の塊で見せる）")
    FIELD(float, mistBallScale, 2.0f, "…その大きさ（倍率。塊の半径 2.4 m の時）", HIKARI::Range(0.1f, 20.0f))
    FIELD(HIKARI::VfxAsset, mistBurstEffect, {}, "…当たって弾けた時に 1 度出すエフェクト（空なら出さない）")
    FIELD(float, mistBurstScale, 0.6f, "…その大きさ（倍率）", HIKARI::Range(0.1f, 20.0f))
    FIELD(float, mistBallSmoke, 0.5f, "…玉が通った所に置く流体の煙の濃さ（追跡戦の霧の塊に対する割合）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, mistBallSmokeRadius, 0.6f, "…その煙を入れる球の半径（同じ割合）", HIKARI::Range(0.1f, 2.0f))
    FIELD(float, mistBallCore, 0.7f,
          "…玉のエフェクト（火）の中に置く、黒い煙の芯の太さ（玉の半径に対する割合。0 で芯を出さない。芯があると、火の"
          "玉が実体のある塊に見える）",
          HIKARI::Range(0.0f, 1.5f))
    FIELD(float, mistWispRadius, 0.28f, "細い煙の筋（漏れる煙・口へ引かれる煙）：煙を入れる球の半径（塊の半径に対する倍率）",
          HIKARI::Range(0.05f, 1.0f))
    FIELD(float, mistWispDensity, 2.4f, "…通った所に置く煙の濃さ", HIKARI::Range(0.0f, 20.0f))
    FIELD(HIKARI::VfxAsset, breathEffect, {},
          "ブレス：口先から吐く向きへ流れる、炎と黒煙の流れのエフェクト（続くもの。入力 power。空なら出さない）",
          HIKARI::Group("ブレス"))
    FIELD(HIKARI::VfxAsset, breathGroundEffect, {},
          "…吐いた火が地面に着いた所から、吐く向きへ地面を這う火と黒煙の波のエフェクト（続くもの。入力 power。着く所に"
          "置き、局所の +Z を吐く向き（水平）へ向ける。空なら出さない）")
    FIELD(float, breathJetFuel, 150.0f, "…口先から噴く燃料の濃さ（頭の煙の域。0 で火を噴かない）",
          HIKARI::Range(0.0f, 2000.0f))
    FIELD(float, breathJetSmoke, 70.0f, "…口先から噴く黒煙の強さ", HIKARI::Range(0.0f, 2000.0f))
    FIELD(float, breathJetRadius, 0.36f, "…噴き出す球の半径（頭の大きさに対する倍率）", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, breathJetSpeed, 34.0f, "…噴き出す速さ (m/秒)", HIKARI::Range(0.0f, 58.0f))
    FIELD(int, breathGroundStreams, 4,
          "…その先：吐く向きへ滑って行く、煙を置く点の数（プレイヤーのまわりの技の煙の域。0 で出さない。炎の流れの"
          "エフェクトに重ねる、流体の黒煙）",
          HIKARI::Range(0, 8))
    FIELD(float, breathGroundSpeed, 30.0f, "…点が進む速さ (m/秒)", HIKARI::Range(1.0f, 58.0f))
    FIELD(float, breathGroundRadius, 1.5f, "…煙を入れる球の半径 (m。口の側。先へ行くほど太くなる)", HIKARI::Range(0.2f, 8.0f))
    FIELD(float, breathGroundDensity, 3.5f, "…通った所に置く煙の濃さ", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, breathGroundHeat, 0.0f,
          "…煙の中の熱い芯の温度（口の側だけ。域の資産の光り始める温度より上で光る。域の光の色は雷の紫なので、ふだんは 0）",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, bodySurgeEmber, 0.25f, "突進：体じゅうの火の量（首のすぐ後ろの節の火に対する割合。尾まで燃える）",
          HIKARI::Range(0.0f, 4.0f), HIKARI::Group("頭の火"))
    FIELD(float, arenaBoltWidthScale, 0.85f,
          "島の上の戦いの落雷：雷の芯の幅の倍率（細く鋭い光にする。入りの演出の雷は変えない）", HIKARI::Range(0.05f, 2.0f),
          HIKARI::Group("雷"))

    FIELD(HIKARI::Color3, boltColor, (HIKARI::Color3{0.66f, 0.6f, 1.0f}), "雷の色", HIKARI::Group("雷"))
    // 落ちた瞬間の雷の明るさ（画面の白が 1。入りの演出の雷と、追い付いた時の雷）
    static constexpr float boltIntensity = 26.0f;
    static constexpr float boltWidth = 0.2f;           // 落ちた瞬間の雷の芯の幅の半分 (m)
    static constexpr float boltLeaderIntensity = 3.0f; // 予兆（先駆けの放電）の明るさ（画面の白が 1）
    static constexpr float boltLeaderWidth = 0.05f;    // 予兆の芯の幅の半分 (m)
    static constexpr float boltJag = 0.085f;           // 雷の折れ曲がりの大きさ（長さに対する割合）
    static constexpr float boltHalo = 6.0f;            // 光のにじみの幅（芯の幅の何倍か）
    static constexpr float boltHaloStrength = 0.3f;    // 光のにじみの強さ
    static constexpr int boltBranches = 7;             // 落ちた瞬間の枝の数
    // 追跡戦の雷（道を横切る長い線）：折れ曲がりの大きさ (m。列・段が読める細かさ)
    static constexpr float boltLineJagMeters = 1.0f;
    static constexpr float boltLineLeaderWidth = 0.1f;     // 追跡戦の雷：予兆の線の芯の幅の半分 (m)
    static constexpr float boltLineLeaderIntensity = 1.1f; // 追跡戦の雷：予兆の線の明るさ（落ちる直前。画面の白が 1）
    // 追跡戦の雷：予兆の線の、出た瞬間の明るさ（落ちる直前に対する割合）
    static constexpr float boltLineLeaderStart = 0.25f;
    // 追跡戦の雷：落ちた瞬間の明るさ（画面の白が 1）
    // 追跡戦の雷は、プレイヤーのすぐそばを何本も通ります。上げすぎると、画面を白く塗りつぶして、
    // 芯と枝の形が見えなくなります。
    static constexpr float boltLineIntensity = 9.0f;
    static constexpr int boltLineBranches = 5; // 追跡戦の雷：落ちた瞬間の枝の数
    // 追跡戦の雷：予兆の「帯電した帯」の半分の幅 (m。当たる幅の目安にする)
    // 雷が落ちる前から、落ちる線のまわりに淡い光の帯が見えます。当たる幅（規則の boltHalfWidth・boltHalfHeight）
    // より少し狭くすると、帯の外へ出れば確かに外れます。
    static constexpr float boltLineSheathWidth = 1.9f;
    static constexpr float boltLineSheathIntensity = 0.4f; // 追跡戦の雷：帯電した帯の明るさ（落ちる直前。画面の白が 1）
    static constexpr int boltLineCrackles = 6; // 追跡戦の雷：予兆の間、線のまわりで弾ける火花の数（落ちる直前）
    static constexpr float boltLineCrackleReach = 2.6f; // 追跡戦の雷：予兆の火花が線から伸びる長さ (m)
    static constexpr float boltLineFlashWidth = 2.3f;   // 追跡戦の雷：落ちた瞬間に線ぜんたいが光る帯の半分の幅 (m)
    // 追跡戦の雷：落ちた瞬間に線ぜんたいが光る帯の明るさ（画面の白が 1）
    static constexpr float boltLineFlashIntensity = 0.28f;
    static constexpr float boltLineShakeScale = 0.45f; // 追跡戦の雷：カメラの揺れの倍率（何本も続けて落ちるので弱める）
    FIELD(HIKARI::VfxAsset, boltStrikeEffect, (HIKARI::VfxAsset{"a164a5a4a92c96785088782bf8dc3ddf"}),
          "落ちた瞬間に出す一度きりのエフェクト（SerpentBoltStrike：閃光・まわりを照らす光・画面の衝撃・火花）")
    FIELD(HIKARI::VfxAsset, arenaBoltStrikeEffect, {},
          "…島の上の戦いの落雷で、代わりに出すエフェクト（SerpentArenaStrike：光を弱く狭くし、線の火花を除いたもの。"
          "プレイヤーのすぐそばへ続けて落ちても、画面ぜんたいが白く飛ばない。空なら上と同じものを出す）")
    FIELD(float, boltStrikeScale, 1.0f, "…落ちた所に出す大きさ（0 で出さない。追跡戦の雷では出さない）",
          HIKARI::Range(0.0f, 8.0f),
          HIKARI::Tip("追跡戦の雷は空を横切る線で、落ちる所が無いので出しません（プレイヤーのそばで光らせると、灯りが"
                      "筋斗雲と空気を照らして、画面ぜんたいが白く飛びます）。"))
    FIELD(float, boltOriginScale, 0.45f, "…雷の出る所（体の上）に出す大きさ（0 で出さない）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, feelShake, 0.5f, "島の上の戦いの手応え：強さ 1 の揺れ幅 (m。強さの 2 乗を掛ける)", HIKARI::Range(0.0f, 3.0f),
          HIKARI::Tip("強さは大蛇（Serpent）の「島の上の戦いの手応え」の項目。頭に命中・噛まれた・刺さった・崩れなど。"))
    FIELD(int, feelShakeFrames, 50, "…強さ 1 の揺れの長さ (F。強さが小さいほど短い。60 で 1 秒)", HIKARI::Range(1, 120))
    FIELD(float, feelShakeFrequency, 22.0f, "…揺れの速さ（回/秒）", HIKARI::Range(1.0f, 60.0f))
    FIELD(float, feelShakeFov, 2.5f, "…強さ 1 の画角の揺れ (度)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, feelRumble, 1.0f, "…強さ 1 のコントローラーの振動（強さの 2 乗を掛ける。0 で出さない）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(int, feelRumbleFrames, 16, "…その振動の長さ (F)", HIKARI::Range(1, 120))
    FIELD(float, boltShake, 0.45f, "落ちた時のカメラの揺れ幅 (m。プレイヤーのすぐそばに落ちた時)", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, boltShakeRange, 70.0f, "…これより遠くに落ちた雷では揺らさない (m)", HIKARI::Range(1.0f, 500.0f))
    static constexpr int boltShakeFrames = 26;         // …揺れの長さ (F)
    static constexpr float boltShakeFrequency = 26.0f; // …揺れの速さ (Hz)
    static constexpr float boltShakeFov = 2.5f;        // …視野角の広がり (度。すぐそばに落ちた時)

    FIELD(HIKARI::Color3, showTracerColor, (HIKARI::Color3{1.0f, 0.8f, 0.5f}), "最後の一発の光の筋の色",
          HIKARI::Group("入りの演出の見た目"))
    FIELD(float, showTracerIntensity, 14.0f, "光の筋の明るさ（画面の白が 1。0 で出さない）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, showTracerWidth, 0.1f, "光の筋の芯の幅の半分 (m)", HIKARI::Range(0.01f, 1.0f))
    FIELD(float, showTracerLength, 0.45f, "光の筋が後ろへ引く長さ（飛ぶ道のりに対する割合）", HIKARI::Range(0.05f, 1.0f))
    FIELD(HIKARI::Color3, showSplashColor, (HIKARI::Color3{0.92f, 0.93f, 1.0f}), "雲海を破る所の雲のしぶきの色")
    static constexpr float showSplashDensity = 1.3f; // 雲のしぶきの濃さ（0 で出さない）
    static constexpr float showSplashLight = 1.7f;   // 雲のしぶきの光の受け方（体の煙に対する倍率。大きいほど白い）
    static constexpr float showSplashRadius = 5.0f;  // 雲のしぶきの塊の半径 (m)
    // 破った瞬間に、雲が柱のまわりに噴き上がる長さ (m。崖の縁を越えると島からも見える)
    static constexpr float showCrownReach = 120.0f;
    static constexpr float showCrownSeconds = 2.8f;  // 破った瞬間の雲が噴き上がって消える長さ (秒)
    static constexpr float showSplashReach = 24.0f;  // その後、根元で湧き続ける雲が噴き上がる長さ (m)
    static constexpr float showSplashSeconds = 1.9f; // 根元で湧く雲の塊 1 つが広がって消える長さ (秒)
    static constexpr float showArcPeriod = 2.4f;     // 回っている間に体から放電が走る間隔 (秒。0 で出さない)
    static constexpr float showArcReach = 20.0f;     // 体から走る放電の長さ (m)
    static constexpr float showArcGain = 0.4f;       // 体から走る放電の太さと明るさ（雷に対する倍率）
    static constexpr int showRoarBolts = 3;          // 吠えた時に体から落ちる雷の数（0 で出さない）
    static constexpr float showRoarReach = 42.0f;    // 吠えた時の雷の長さ (m)
    static constexpr float showRoarGain = 0.7f;      // 吠えた時の雷の太さと明るさ（雷に対する倍率）
    // 回っている間の雷（演出の拍 Final.Bolt）の数（0 で出さない）
    // 頭の後ろ 14 m から 10 m おきの体から、少しずつ遅らせて落ちる。落とす時刻は演出の資産の拍で決める。
    static constexpr int showBoltCount = 4;
    static constexpr float showBoltReach = 50.0f; // 回っている間の雷の長さ (m)
    static constexpr float showBoltGain = 0.9f;   // 回っている間の雷の太さと明るさ（雷に対する倍率）
    // 回っている間の雷の下への寄せ（0 で体から外へ。大きいほど真下へ）
    // 吠えた時の雷は 0.55。
    static constexpr float showBoltDown = 1.0f;
    NOTE("入りの演出の間（大蛇が決まった道筋をたどっている間）だけの見た目です。当たりはありません。追跡戦の雷と霧は"
         "上の「雷」「吐き出す霧の塊」で調整します。")

    FIELD(int, previewMode, 0, "確認用の動き（0 無し／1 場の上を回る／2 崖の下から噴き上がる／3 回りながら雷と霧を出す）",
          HIKARI::Group("確認用", false), HIKARI::Range(0, 3))
    static constexpr float previewSpeed = 24.0f;  // 確認用の動き：速さ (m/秒)
    static constexpr float previewRadius = 3.2f;  // 確認用の動き：体の半径 (m)
    static constexpr float previewLength = 90.0f; // 確認用の動き：体の長さ (m)
    static constexpr float previewCharge = 0.0f;  // 確認用の動き：雷を溜めている強さ（0〜1）
    // 確認用の動き：回る中心・噴き上がる所
    static constexpr HIKARI::Vec3 previewCenter = HIKARI::Vec3{0.0f, 3428.0f, 0.0f};
    static constexpr float previewOrbit = 34.0f; // 確認用の動き：回る半径 (m)
    NOTE("確認用の動きは、規則の部品が無くても体の見た目を確かめるためのものです。ふだんは 0 にします。")

    SerpentLookState state;
};

} // namespace Project_TD2_2
