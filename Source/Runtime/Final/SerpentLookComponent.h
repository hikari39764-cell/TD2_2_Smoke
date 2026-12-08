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
    // 体に付いて動く域の中心が進む速さ（ならした値）と、前のフレームの狙い。
    HIKARI::GameProjectFloat3 bodyVelocity{};
    HIKARI::GameProjectFloat3 bodyTarget{};
    // 体に付いて動く域：頭が速すぎて煙を入れられない状態が続いている秒（続いたら域を消す）。
    float bodyFastSeconds = 0.0f;
    // 体に付いて動く域を（出し直して）置いてからの秒（煙が満ちるまで、煙の管を消さない）。
    float bodyAgeSeconds = 0.0f;
    float core = 1.0f;
    // 吠えた時の押しを出した。
    bool roarSent = false;
    // 頭が進んだ道のり (m。煙のこぶを道のりで刻む)、次に体から煙を噴き出させるまでの秒、噴き出させた回数。
    float travel = 0.0f;
    float popClock = 0.0f;
    uint32_t popSerial = 0u;
    // この前のフレームに送った物がすべて受け付けられた。
    bool accepted = true;
    // 確かめ用：最後のフレームに送った注入の数と、記録を書いてからのフレーム。
    int sent = 0;
    int traceFrames = 0;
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
    FIELD(float, lookDensity, 2.2f, "煙の濃さ（大きいほど向こうが透けない）", HIKARI::Range(0.05f, 8.0f))
    FIELD(float, lookRadiusScale, 1.0f, "体の太さ（規則の太さに掛ける倍率。当たりは変わらない）",
          HIKARI::Range(0.2f, 4.0f))
    FIELD(float, lookErosion, 1.6f, "輪郭の崩れ（0 でつるりとした管。大きいほどもこもこ）", HIKARI::Range(0.0f, 1.6f))
    FIELD(float, lookEdgeHardness, 8.0f, "縁の硬さ（大きいほど縁がはっきり）", HIKARI::Range(0.5f, 12.0f))
    FIELD(float, lookBillowSize, 2.2f, "大きい模様の大きさ (体の半径に対する倍率)", HIKARI::Range(0.5f, 12.0f))
    FIELD(float, lookDetailSize, 1.1f, "細かい模様の大きさ (体の半径に対する倍率)", HIKARI::Range(0.1f, 6.0f))
    FIELD(float, lookDetailAmount, 0.45f, "細かい模様で縁を削る強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookFlowSpeed, 5.0f, "模様が尾へ流れる速さ (m/秒)", HIKARI::Range(-40.0f, 40.0f))
    FIELD(float, lookTwist, 0.045f, "体のまわりのねじれ (rad/m)", HIKARI::Range(-1.0f, 1.0f))
    FIELD(float, lookSpin, 0.5f, "体のまわりを回る速さ (rad/秒)", HIKARI::Range(-6.0f, 6.0f))
    FIELD(int, lookSteps, 16, "体の太さを横切る間に煙を数える回数（多いほど滑らかで重い。近くでは自動で増える）",
          HIKARI::Range(4, 24))
    FIELD(float, lookFormShade, 0.9f, "丸みの陰（0 で平ら。大きいほど、こぶの谷と太陽の反対側が暗い）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookFineShade, 0.6f, "細かいこぶの陰（0 で付けない）", HIKARI::Range(0.0f, 1.0f))

    FIELD(float, lookHeadScale, 1.22f, "頭の太さ（体の太さに対する倍率）", HIKARI::Group("頭と尾"), HIKARI::Range(0.5f, 3.0f))
    FIELD(float, lookHeadLength, 1.5f, "頭の先の丸みの長さ (体の半径に対する倍率)", HIKARI::Range(0.3f, 6.0f))
    FIELD(float, lookNeckLength, 3.0f, "頭から体の太さへ戻る長さ (体の半径に対する倍率)", HIKARI::Range(0.3f, 12.0f))
    FIELD(float, lookTailLength, 26.0f, "尾が細くなる長さ (m)", HIKARI::Range(0.5f, 120.0f))
    FIELD(float, lookPulse, 0.07f, "体の太さの脈（0 で一定）", HIKARI::Range(0.0f, 0.4f))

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
    FIELD(float, coreModelScale, 0.65f,
          "モデルの大きさ（煙の体の半径に対する、体の半幅の倍率。頭・体・尾が一緒に変わる）", HIKARI::Range(0.1f, 1.5f),
          HIKARI::Tip(
              "煙の形と濃さは変わりません（煙は下の「煙の…の基準」の項目で決まります）。大きいほど、モデルが煙の面に"
              "近づいて、皮が煙の谷から見えます。小さいと、煙の奥の芯になります。"))
    FIELD(float, coreModelHeadScale, 1.0f,
          "頭のモデルの大きさ（体と同じ倍率を 1 とした倍率。1 で、頭と体の継ぎ目が模型のまま合う）",
          HIKARI::Range(0.5f, 2.0f))
    FIELD(float, coreModelForward, 1.2f, "頭のモデルを前へ出す距離（煙の体の半径に対する倍率。負で後ろ）",
          HIKARI::Range(-1.0f, 2.5f),
          HIKARI::Tip(
              "煙の頭は、頭の中心からずっと前まで伸びています（煙の鼻先は、およそ 2.0）。前へ出すほど、モデルの鼻面が"
              "煙の先から出ます。体のモデルは、頭のモデルのすぐ後ろから並びます（頭の中心より前は、頭と同じ向きに"
              "まっすぐ並べます）。"))
    FIELD(
        float, corePieceSpacing, 0.97f,
        "体のモデルの部品を並べる間隔（部品の長さに対する倍率。1 で端と端がちょうど合う）", HIKARI::Range(0.5f, 1.0f),
        HIKARI::Tip("体のモデルは曲げられないので、一節の半分ずつを道筋に沿って並べています。小さくすると部品が重なり、"
                    "曲がった所の外側にできる隙間が減りますが、重なった所で皮の模様がずれます。"))
    FIELD(float, coreHeadScale, 0.62f,
          "煙の頭の基準の大きさ（煙の体の半径に対する倍率。頭を包む煙の形と量が、これに比例する）",
          HIKARI::Range(0.1f, 2.0f))
    FIELD(float, coreHeadForward, 0.0f, "煙の頭を前へ出す距離（煙の頭の基準の大きさに対する倍率。負で後ろ）",
          HIKARI::Range(-3.0f, 3.0f))
    FIELD(float, coreBodyScale, 0.26f,
          "煙の芯の太さ（煙の体の半径に対する倍率。体を包む煙の管と流体の煙が、これに比例する）",
          HIKARI::Range(0.1f, 1.5f))
    FIELD(float, coreNeckScale, 0.78f, "首の所の煙の芯の太さ（煙の芯の太さに対する倍率。頭のすぐ後ろ）",
          HIKARI::Range(0.3f, 1.5f))
    FIELD(float, coreNeckLength, 5.0f, "首から体の太さへ戻る長さ（煙の芯の半径に対する倍率）",
          HIKARI::Range(0.5f, 20.0f))
    FIELD(float, coreShellScale, 3.4f, "体を包む煙の管の太さ（煙の芯の半径に対する倍率。0 で管を出さない）",
          HIKARI::Range(0.0f, 5.0f),
          HIKARI::Tip("煙の管が大蛇の肌です。大きいほど実体が煙の奥に隠れ、輪郭の崩れ（体の煙の項目）も大きく取れます。"
                      "小さいと、実体を隠すために輪郭の崩れが自動で抑えられ、つるりとした管になります。"))
    FIELD(float, coreShellErosion, 0.5f, "体と頭を包む煙の管の、輪郭の崩れ（体の煙の「輪郭の崩れ」の代わりに使う）",
          HIKARI::Range(0.0f, 1.6f),
          HIKARI::Tip("大きいほどもこもこしますが、谷が深くなって煙の管が痩せ、縁が透けます。実体が出ない所までで自動で"
                      "抑えられます。"))
    FIELD(float, coreHeadSmoke, 1.4f, "頭を包む煙の太さ（煙の頭の基準の大きさに対する倍率）", HIKARI::Range(0.3f, 3.0f),
          HIKARI::Tip("小さいほど、頭のモデルの輪郭が煙からはっきり出ます。大きいと、頭が煙の塊になります。"))
    FIELD(float, coreHeadSmokeForward, 3.3f,
          "頭を包む煙の先の位置（頭の中心から前へ。煙の頭の基準の大きさに対する倍率）", HIKARI::Range(0.5f, 4.5f))
    FIELD(float, coreShellSun, 0.1f, "体と頭を包む煙の管の、太陽の光の受け方に掛ける倍率（小さいほど黒い）",
          HIKARI::Range(0.0f, 2.0f),
          HIKARI::Tip("大きいと、太陽の方を向いて見た時に、煙の縁が明るく透けます（黒い煙に見えなくなる）。"))
    FIELD(float, coreShellSky, 0.25f,
          "体と頭を包む煙の管の、空の光の受け方に掛ける倍率（大きいほど、こぶの頂が灰色に浮く）",
          HIKARI::Range(0.0f, 16.0f))
    FIELD(float, coreShellLocal, 0.08f,
          "体と頭を包む煙の管の、雷などの光の受け方に掛ける倍率（大きいと、雷のそばの体が白く飛ぶ）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(
        float, coreHeadClear, 1.9f,
        "頭のモデルのまわりの煙の管を消す長さ（目から後ろへ。煙の体の半径に対する倍率。その後ろで、だんだん濃くなる）",
        HIKARI::Range(0.0f, 3.0f),
        HIKARI::Tip(
            "煙の管（シェーダーの煙）は、頭のモデルに薄く掛かると、縞になって透けて見えます。頭のモデルが出ている所は"
            "煙の管を消し、頭の後ろからを厚い煙にします（頭のまわりの煙は、流体の煙が受け持ちます）。小さいほど、"
            "頭の後ろ寄りまで煙の管が掛かります。"))
    FIELD(float, coreEyeGlint, 1.0f, "煙に描く目の光の強さ（「目」の項目の光の強さに掛ける倍率。0 で描かない）",
          HIKARI::Range(0.0f, 4.0f),
          HIKARI::Tip("目そのものは、体をすべて煙で見せる時は頭の煙のエフェクトの中の熱い煙が、皮のあるモデルで出す時は"
                      "モデルの材質が光らせます。ここは、その上に重ねる、煙に描く細長い光です（遠くからでも目が分かる。"
                      "吠えた時は強まる）。小さくすると、近くで元の目の光がよく見えます。"))
    FIELD(float, coreRoarSeconds, 1.7f, "吠えている長さ (秒。口のまわりの煙が強まる間。口は開かない)",
          HIKARI::Range(0.1f, 6.0f))
    FIELD(float, coreCoatRate, 1.2f, "流体の煙：体に沿って足す煙の強さに掛ける倍率（中の実体がある時）",
          HIKARI::Range(0.0f, 16.0f))
    FIELD(float, coreCoatRadius, 1.0f, "流体の煙：煙を入れる球の半径（体を包む煙の管の半径に対する倍率）",
          HIKARI::Range(0.2f, 3.0f),
          HIKARI::Tip(
              "1 より少し大きくすると、体がすっぽり流体の煙に入ります。小さいと、煙が体の横に丸い玉になって付きます。"))
    FIELD(float, coreCoatOrbit, 0.5f,
          "流体の煙：煙を入れる球の中心が背骨から離れる距離（体を包む煙の管の半径に対する倍率）",
          HIKARI::Range(0.0f, 2.0f),
          HIKARI::Tip("こぶごとに向きと距離が変わり、煙の体の輪郭がでこぼこになります。0 で、まっすぐな煙の管。"))
    FIELD(float, coreCoatSpread, 3.14f, "流体の煙：煙を入れる点を、背の側から左右へ振る幅 (rad。3.14 で体のまわり全部)",
          HIKARI::Range(0.0f, 3.14f),
          HIKARI::Tip("球の中心をずらす向きの幅です。小さいほど、煙が背の側へ盛り上がります。"))
    FIELD(
        float, coreCoatGrow, 0.4f, "流体の煙：頭から、煙が厚くなりきる所までの長さ（体の長さに対する割合）",
        HIKARI::Range(0.05f, 1.0f),
        HIKARI::Tip("頭の近くは煙を少し薄くして首の輪郭を残し、後ろへ行くほど煙を濃く・太くして、尾は煙に溶かします。"))
    FIELD(float, coreCoatFront, 0.8f, "流体の煙：頭の近くの煙の強さ（厚くなりきった所に対する割合）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, coreCoatRearRadius, 1.2f, "流体の煙：厚くなりきった所で、煙を入れる球の半径に掛ける倍率",
          HIKARI::Range(1.0f, 3.0f))
    FIELD(float, coreCoatScatter, 0.8f,
          "流体の煙：入れた煙を膨らませる勢いに掛ける倍率（小さいほど、なめらかな管になる）", HIKARI::Range(0.0f, 2.0f),
          HIKARI::Tip(
              "煙は、通り道のこぶごとに決まった向きへ押されます。体が通り過ぎる間、同じ所から膨らみ続けて、大きいこぶに"
              "育ちます。上げすぎると、煙が体から離れて流れます。"))
    FIELD(float, coreKnotRadius, 0.5f, "流体の煙：小さいこぶ（1 つおきの点）の球の半径（大きい球に対する倍率）",
          HIKARI::Range(0.2f, 1.0f),
          HIKARI::Tip(
              "大きい球だけだと、煙の輪郭が大きい玉の並びになります。小さい球を、別の向きへ外寄りに置いて崩します。"))
    FIELD(float, coreKnotOrbit, 0.75f,
          "流体の煙：小さいこぶの中心が背骨から離れる距離（体を包む煙の管の半径に対する倍率）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, coreKnotPush, 1.5f, "流体の煙：小さいこぶを外へ押す勢い（大きい球に対する倍率）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, coreCoatCarry, 0.0f,
          "流体の煙：入れた煙が体と一緒に進む割合（0 でその場に置いて行く。大きいほど体に沿って流れる）",
          HIKARI::Range(0.0f, 0.9f),
          HIKARI::Tip("体は頭の通った道をたどるので、置いて行った煙の中を体が通り続けます（0 でも体は煙に包まれる）。"
                      "大きくすると、曲がる所で煙がまっすぐ飛び出して、体から離れた雲になります。"))
    FIELD(float, coreHeadCover, 0.0f, "流体の煙：頭を煙で覆う度合い（0 で頭の上と鼻筋だけ。1 で鼻先まですっぽり）",
          HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("0 では、目と鼻面の皮が煙の下の縁から見えます。1 では、頭が煙の塊になります。"))
    FIELD(float, coreManeSmoke, 0.4f,
          "流体の煙：頭のまわり（頭の上と両頬）に置く煙の強さ（頭が置く煙の濃さに対する倍率）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, coreMouthSmoke, 0.15f,
          "流体の煙：口のまわりから漏れる煙の強さ（頭が置く煙の濃さに対する倍率。0 で出さない）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, coreMouthRoar, 8.0f, "流体の煙：吠えた時に、口のまわりの煙が強まる分（倍率に足す）",
          HIKARI::Range(0.0f, 20.0f))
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
    FIELD(HIKARI::Vec3, fluidStageSize, (HIKARI::Vec3{90.0f, 160.0f, 112.0f}),
          "舞台の域の大きさ (m。資産の域と同じ値にする。頭がこの外へ出たら、体に付いて動く域へ切り替える)")
    FIELD(HIKARI::Vec3, fluidStageCenter, (HIKARI::Vec3{0.0f, 20.0f, 24.0f}),
          "舞台の域の中心（舞台の印から。資産の域と同じ値にする）")
    FIELD(HIKARI::Vec3, fluidBodySize, (HIKARI::Vec3{128.0f, 64.0f, 128.0f}),
          "体に付いて動く域の大きさ (m。資産の域と同じ値にする。域は回さず、世界の軸にそろえたまま体の尾寄りを追う)")
    FIELD(float, fluidBodyAnchorShare, 0.58f,
          "体に付いて動く域：中心を置く所（頭から、煙の体の長さに対するこの割合だけ後ろの、背骨の上）",
          HIKARI::Range(0.3f, 0.8f),
          HIKARI::Tip("大きいほど域が尾の側へ寄り、尾の後ろに残る煙の余地が広がります（頭には頭の域があるので、頭の前は"
                      "狭くてよい）。大きすぎると、首の煙が域の端に掛かって薄くなります。"))
    FIELD(float, fluidBodyFollowSeconds, 0.6f, "体に付いて動く域：狙いの所へ寄せる速さ（秒。小さいほど速い）",
          HIKARI::Range(0.02f, 3.0f),
          HIKARI::Tip("域が速さや向きを変えると、中の煙がぜんぶ一緒に少し滑ります（エンジンは、域の動きを 0.1 秒遅れで"
                      "打ち消す）。大きいほど域がゆっくり動いて、滑りが目立ちません。大きすぎると、急に曲がった時に"
                      "体が域の端へ寄ります。"))
    FIELD(float, fluidBodyLeadSeconds, 0.5f,
          "体に付いて動く域：狙いの進む速さをならす長さ（秒。この速さの分だけ、域を先へ進める）",
          HIKARI::Range(0.05f, 2.0f),
          HIKARI::Tip("小さいほど、曲がった時に域がすぐ向きを変えます（煙が滑りやすい）。大きいほど、域はなめらかに"
                      "動きますが、急に曲がった後しばらく、元の向きへ進み続けます。"))
    FIELD(float, fluidBodyRestartMeters, 60.0f,
          "体に付いて動く域：狙いの所からこれより離れたら、追わずに空の域を出し直す (m)", HIKARI::Range(20.0f, 200.0f),
          HIKARI::Tip("煙の入った域を一気に動かすと、中の煙がまるごと付いて来ます。離れすぎた時は、域を消して、空の域を"
                      "狙いの所へ出します。"))
    FIELD(float, fluidBodyEmitShare, 0.76f,
          "体に付いて動く域：煙を入れなくなる丸い境（域の中心から面までを 1 とした割合）", HIKARI::Range(0.3f, 1.0f),
          HIKARI::Tip("資産の域の端には、煙を吸って消す丸い殻（Edge Absorb）があります。その内側の半径（0.78）より少し"
                      "小さくします。大きいと、入れた煙がすぐ殻に吸われて、体の端が欠けます。"))
    FIELD(float, fluidEdgeFade, 6.0f, "体に付いて動く域：煙を入れなくなる境の手前、この距離で入れる煙を絞る (m)",
          HIKARI::Range(0.5f, 40.0f))
    FIELD(float, fluidBodyMaxSpeed, 56.0f,
          "体に付いて動く域：頭がこれより速い間は煙を入れない (m/秒。域が 60 m/秒より速く動くと、煙の流れが"
          "合わなくなる)",
          HIKARI::Range(5.0f, 60.0f),
          HIKARI::Tip("この速さを超えた状態が続く間は、体に付いて動く域そのものを消し、体は煙の管で見せます（逃げる所"
                      "など）。遅くなると域を出し直します。域そのものも、この速さより速くは動かしません。頭の煙の"
                      "エフェクト（頭に付く域）は、速さに関係なく出します。"))
    FIELD(float, fluidBodyFillSeconds, 1.5f,
          "体に付いて動く域を出し直してから、煙の管を消し始めるまでの秒（その間、体は煙の管で見せる）",
          HIKARI::Range(0.0f, 10.0f),
          HIKARI::Tip("出し直した域は空なので、すぐ管を消すと、域に煙が満ちるまで体が見えなくなります（速すぎて域を"
                      "消した後や、離れすぎて出し直した後）。短いと体が一瞬消え、長いと管と煙が重なる時間が延びます。"))
    FIELD(float, fluidStageLingerSeconds, 12.0f, "舞台の域：大蛇が離れてから、残った煙が消えるまで待つ秒",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, fluidShowRadiusScale, 2.0f, "演出の間の体の太さ（倍率。煙の管と流体の両方。当たりは無い）",
          HIKARI::Range(0.5f, 4.0f))
    FIELD(float, fluidChaseRadiusScale, 1.25f, "追跡戦の間の体の太さ（倍率。煙の管と流体の両方。当たりは変わらない）",
          HIKARI::Range(0.3f, 4.0f))
    FIELD(float, fluidCoreScale, 0.0f, "流体が体を覆っている間の、中の煙の管の体の太さ（倍率。0 で体の管を見せない。頭は変えない）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(
        HIKARI::VfxAsset, fluidChunkEffect, {},
        "胴と尾の煙の源（SerpentBodyChunk：模型の一節の太さと長さの、煙の源。体をすべて煙で見せる時に使う）",
        HIKARI::Tip("指定すると、胴と尾は、この源を頭のすぐ後ろから尾の先まで背骨に沿って並べて、流体の域へ煙を入れて"
                    "作ります（頭は「頭の煙のエフェクト」）。煙の管（シェーダーの煙）の体は出しません。頭と同じ流体の煙"
                    "なので、頭・胴・尾の色と質感がそろいます。空にすると、前の作り（煙の管＋球の煙）に戻ります。"
                    "煙の量・むら・輪郭へ引き戻す強さは、エフェクトの資産で調整します。"))
    FIELD(
        int, fluidChunkCount, kSerpentChunkCapacity,
        "…並べる数の上限（流体の域 1 つが受けられる源は 16 個までで、域が自分で 2 つ使う）",
        HIKARI::Range(2, kSerpentChunkCapacity),
        HIKARI::Tip("一節の長さは、モデルの大きさ（中の実体の「モデルの大きさ」）で決まります。数が足りない長さの体は、"
                    "尾を前へ寄せて短く見せます。"))
    FIELD(float, fluidChunkAmount, 1.0f, "…煙の量（エフェクトの入力 amount へ渡す倍率）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, fluidChunkSpacing, 0.97f, "…並べる間隔（一節の長さに対する倍率。1 で端と端がちょうど合う）",
          HIKARI::Range(0.5f, 1.2f))
    FIELD(float, fluidChunkTailTip, 0.2f, "…尾の先の太さ（体の太さに対する倍率）", HIKARI::Range(0.05f, 1.0f))
    FIELD(int, fluidEmitters, 14, "体に沿って煙を入れる点の数（頭の 1 つは別。胴と尾の煙の源を使う時は使わない）",
          HIKARI::Range(2, 22))
    FIELD(float, fluidEmitLength, 150.0f, "頭から、煙を入れる点を並べる長さの上限 (m。その先は残った煙が体になる)",
          HIKARI::Range(5.0f, 400.0f))
    FIELD(float, fluidEmitRadius, 0.85f, "煙を入れる球の半径（体の半径に対する倍率）", HIKARI::Range(0.2f, 2.5f))
    FIELD(float, fluidHeadDensity, 8.0f, "頭が通った所に置く煙の濃さ", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, fluidShowBodyRate, 16.0f, "体に沿って足し続ける煙の強さ：演出（煙が長く残る域）", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, fluidShowScatter, 0.7f, "演出の間、入れた煙を散らす勢いに掛ける倍率（噴き出し・膨らみ・後ろへの流れ・垂れ）",
          HIKARI::Range(0.0f, 3.0f),
          HIKARI::Tip("演出の体は太いので、散らす勢いも太さに合わせて大きくなります。大きいと体が広がって薄くなり、小さいと"
                      "くっきりした綱になります（0.45 で綱、1 で広く散る雲）。足し続ける強さと合わせて決めます。"))
    FIELD(float, fluidChaseBodyRate, 40.0f, "体に沿って足し続ける煙の強さ：追跡戦（煙が早く消える域）",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, fluidOrbit, 0.7f, "煙を入れる点が背骨から離れる距離（体の半径に対する倍率。向きは、こぶごとに決まる）",
          HIKARI::Range(0.0f, 1.5f))
    FIELD(float, fluidLumpSpread, 0.9f, "…こぶの向きから、点ごとに左右へずらす幅 (rad。大きいほど、こぶが体のまわりへ広がる)",
          HIKARI::Range(0.0f, 3.14f))
    FIELD(float, fluidSwirlSpeed, 4.0f, "入れた煙が体のまわりを回る速さ (m/秒)", HIKARI::Range(-40.0f, 40.0f))
    FIELD(float, fluidPuffSpeed, 3.0f, "入れた煙が外へ膨らむ速さ (m/秒)", HIKARI::Range(-20.0f, 40.0f))
    FIELD(float, fluidGustSpeed, 9.0f, "入れた煙が所々で勢いよく噴き出す速さ (m/秒。もこもこした膨らみを作る)",
          HIKARI::Range(0.0f, 60.0f))
    FIELD(float, fluidGustRate, 2.5f, "…噴き出す向きが変わる速さ（回/秒）", HIKARI::Range(0.2f, 20.0f))
    FIELD(float, fluidLumpLength, 6.0f,
          "煙のこぶ 1 つの長さ (m。頭が通った道のりをこの長さで刻み、刻みごとに煙の置き方を変える)",
          HIKARI::Range(1.0f, 60.0f),
          HIKARI::Tip(
              "刻みごとに、煙を寄せる向き・背骨から離す距離・球の大きさ・濃さを決めます（3 つに 1 つほどは、ほとんど"
              "入れない）。後から来る点も、同じ所では同じ置き方で塗り重ねるので、体が丸い管でなく、互い違いに"
              "ずれたこぶの連なりになります。小さいほど細かいこぶ。"))
    FIELD(float, fluidLumps, 1.0f, "…こぶごとの濃さと大きさのむら（0 で一様。1 で、濃い所とほとんど無い所ができる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fluidOrbitVary, 1.0f, "…こぶごとの離れる距離のむら（0 で一様。大きいほど、体の輪郭がでこぼこになる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fluidShedSpeed, 7.0f, "入れた煙が尾の方へ流れる速さ (m/秒。所々。後ろへ筋を引く)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, fluidDripSpeed, 5.0f, "入れた煙が下へ垂れる速さ (m/秒。所々。体の下に煙の幕が下がる)", HIKARI::Range(0.0f, 40.0f))
    FIELD(float, fluidBowSpeed, 16.0f, "頭のすぐ後ろから、煙が外へ押しのけられる速さ (m/秒。0 で出さない。頭が速いほど強い)",
          HIKARI::Range(0.0f, 80.0f))
    FIELD(float, fluidBowStrength, 36.0f, "…押しのけられる煙の強さ", HIKARI::Range(0.0f, 200.0f),
          HIKARI::Tip("頭の後ろの 3 つの点から、こぶごとに大きさと強さを変えて出します。強いほど、頭が通った跡が丸い管で"
                      "なく、こぶの束になります。"))
    FIELD(float, fluidPopInterval, 0.12f, "体から煙が噴き出す間隔 (秒。0 で噴き出させない)", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Tip("頭の後ろの体のあちこちで、そこにある煙を外へ一度強く押します。煙の角が体から次々に突き出して、"
                      "輪郭が崩れます。"))
    FIELD(float, fluidPopSpeed, 28.0f, "…噴き出す速さ (m/秒)", HIKARI::Range(0.0f, 80.0f))
    FIELD(float, fluidPopRadius, 1.1f, "…押す範囲の半径（体の半径に対する倍率）", HIKARI::Range(0.3f, 6.0f))
    FIELD(float, fluidPopReach, 60.0f, "…噴き出させる所の、頭からの長さの上限 (m)", HIKARI::Range(2.0f, 200.0f))
    FIELD(float, fluidPopSwell, 0.25f, "…そのうち、1 つの向きへでなく、まわり全部へ膨らませる割合（0〜1。きのこ状のこぶになる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fluidBoltPush, 0.0f, "雷が落ちた瞬間に、雷の出る所の煙を外へ吹き飛ばす速さ (m/秒。0 で押さない)",
          HIKARI::Range(0.0f, 120.0f))
    FIELD(float, fluidCarry, 0.0f, "入れた煙が頭と一緒に進む割合（0 で、その場に置いて行く。大きいと体から煙がずれる）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fluidHeat, 0.1f, "入れる煙の温度（高いほど昇る。光るのは資産の温度の境から）",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, fluidFlashHeat, 9.0f, "体の中の稲光：熱い煙の温度（資産の光り始める温度より上で光る。0 で出さない）",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, fluidFlashRadius, 0.7f, "体の中の稲光：熱い煙の球の半径（体の半径に対する倍率）", HIKARI::Range(0.1f, 3.0f))
    FIELD(float, fluidFlashStrength, 2.0f, "体の中の稲光：熱い煙の強さ", HIKARI::Range(0.0f, 100.0f))
    FIELD(float, fluidBreachSeconds, 1.8f, "雲海を破った時に、根元から黒い煙が噴き出す長さ (秒。0 で出さない)",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, fluidBreachRadius, 12.0f, "…噴き出す輪の半径 (m)", HIKARI::Range(1.0f, 80.0f))
    FIELD(float, fluidBreachStrength, 24.0f, "…噴き出す煙の強さ", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, fluidBreachSpeed, 30.0f,
          "…煙を置く点が、輪から外と上へ飛び出す速さ (m/秒。だんだん止まる。60 より下に)", HIKARI::Range(0.0f, 120.0f))
    FIELD(float, fluidRoarPush, 10.0f, "吠えた時に、頭のまわりの煙を外へ押す速さ (m/秒。0 で押さない)",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(float, fluidRoarRadius, 40.0f, "…押す範囲の半径 (m)", HIKARI::Range(1.0f, 200.0f))
    FIELD(int, fluidTraceEveryFrames, 0, "確かめ用：このフレーム数ごとに流体の状態を記録へ書く（0 で書かない）",
          HIKARI::Range(0, 600))
    NOTE("体の主役は流体の煙です。頭と体に沿って並んだ点から黒い煙を入れ続け、入れた煙はその場に残って膨らみます"
         "（頭が通った跡が体になる）。色・濃さ・消える速さ・光る色は、流体の域の資産（SerpentFluidStage・"
         "SerpentFluidBody）で調整します。"
         "煙を強く押す値（速さの付く項目）を上げる時は少しずつ：域の流れを弱めるのは資産の drag だけで、体に付いて動く"
         "域と頭の域は弱く（SerpentFluidBody 0.5、SerpentHeadSmoke 0.35）、舞台の域（SerpentFluidStage）は 0 です。"
         "一度付いた風は何秒も（舞台の域では演出の間ずっと）残って、後から入れた煙を体から吹き離します（煙が透けて"
         "散らばり、流すたびに形が変わる）。")

    FIELD(HIKARI::VfxAsset, fluidAbsorbEffect, {},
          "吸い込みの間の流体の域（SerpentAbsorbField。ひょうたんの口と体を入れて、動かさない）",
          HIKARI::Group("吸い込みの煙"))
    FIELD(HIKARI::Vec3, fluidAbsorbSize, (HIKARI::Vec3{128.0f, 80.0f, 128.0f}),
          "…域の大きさ (m。資産の域と同じ値にする。体のうち、この中にある所へ煙を入れる)")
    FIELD(HIKARI::VfxAsset, fluidAbsorbMouthEffect, {},
          "口で煙を食べる源（SerpentAbsorbMouth。口の位置に、口の向きで置く）")
    FIELD(float, fluidAbsorbMouthScale, 3.0f, "…源の大きさ（資産の形に掛ける倍率。口の大きさに合わせる）",
          HIKARI::Range(0.1f, 40.0f))
    FIELD(HIKARI::VfxAsset, fluidAbsorbStreakEffect, {},
          "口へ吸い込まれる気流の筋（SerpentAbsorbStreaks。口の位置に置く。吸い込まれている間だけ出す）")
    FIELD(float, fluidAbsorbStreakHold, 0.45f, "…こらえている間の筋の量（エフェクトの入力 power）",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, fluidAbsorbStreakSurge, 3.0f, "…一気に引かれている間の筋の量（エフェクトの入力 power）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, fluidAbsorbLingerSeconds, 3.0f, "頭まで入りきった後、域を残す秒（残った煙が口へ流れ込み、消えるまで）",
          HIKARI::Range(0.0f, 20.0f))
    FIELD(float, fluidAbsorbChunkAmount, 1.0f, "吸い込みの間、胴と尾の煙の源の量へ掛ける倍率",
          HIKARI::Range(0.0f, 4.0f))
    FIELD(float, fluidAbsorbNeckMeters, 26.0f,
          "…口からこの長さより近い節は、近いほど煙を減らす (m。口へ向かって、煙の体を細く絞る)",
          HIKARI::Range(1.0f, 120.0f))
    FIELD(float, fluidAbsorbNeckAmount, 0.15f, "…口のすぐ前の節の煙の量（倍率）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fluidAbsorbSurgePower, 2.1f,
          "一気に引かれている間に、口の吸い込み・引き・煙の筋を強める倍率（こらえている間は 0.55 倍）",
          HIKARI::Range(1.0f, 4.0f))
    FIELD(float, fluidAbsorbSinkSpeed, 50.0f,
          "口が空気を吸い込む速さ (m/秒。口のまわりの煙が、口へ流れ込む。0 で吸わない)", HIKARI::Range(0.0f, 200.0f))
    FIELD(float, fluidAbsorbSinkRadius, 8.0f, "…吸い込む球の半径 (m)", HIKARI::Range(0.5f, 60.0f))
    FIELD(float, fluidAbsorbPull, 42.0f, "口の前の煙を、口へ引く強さ (m/秒²。口から遠いほど弱い。0 で引かない)",
          HIKARI::Range(0.0f, 300.0f))
    FIELD(float, fluidAbsorbPullReach, 40.0f, "…引く範囲の、口からの長さ (m)", HIKARI::Range(2.0f, 150.0f))
    FIELD(float, fluidAbsorbSwirl, 34.0f, "口の前の煙を、口の軸の回りに回す強さ (m/秒²。0 で回さない)",
          HIKARI::Range(0.0f, 300.0f))
    FIELD(float, fluidAbsorbSwirlRadius, 9.0f, "…回す輪の半径 (m)", HIKARI::Range(1.0f, 60.0f))
    FIELD(int, fluidAbsorbWisps, 12, "体から口へ流れ込む煙の筋の数", HIKARI::Range(0, kSerpentWispCapacity))
    FIELD(
        float, fluidAbsorbWispStrength, 260.0f,
        "…筋の煙の濃さ（1 秒に足す濃さ。筋ごとに 0.5〜1.3 倍に変わり、道の途中でも濃淡が付く。濃すぎると、黒い管に見える）",
        HIKARI::Range(0.0f, 4000.0f))
    FIELD(float, fluidAbsorbWispRadius, 2.2f,
          "…筋の太さ（半径 m。筋ごとに 0.6〜1.4 倍に変わり、口へ近づくほど細くなる）", HIKARI::Range(0.1f, 10.0f))
    FIELD(float, fluidAbsorbWispSeconds, 1.7f, "…体を離れてから口に入るまでの秒（筋ごとに前後する）",
          HIKARI::Range(0.2f, 10.0f))
    FIELD(float, fluidAbsorbWispTurns, 2.4f, "…口に入るまでに、口の軸の回りを回る回数", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, fluidAbsorbWispReach, 55.0f,
          "…筋が出る所：体のうち、尾の先（口の側）からこの長さまで (m。遠い所から出すと、筋が長く薄くなる)",
          HIKARI::Range(5.0f, 200.0f))
    FIELD(float, fluidAbsorbWispWobble, 0.3f, "…筋の道の揺れ（軸からの半径に対する割合。0 でなめらかな渦）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fluidAbsorbWispCarry, 0.6f,
          "…筋が、まわりの空気を連れて行く割合（筋の進む速さに対して。0 で連れて行かない）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, fluidAbsorbImplodeSeconds, 0.06f,
          "引きが始まった時に、遠くから口へ一斉に飛び込む筋（気流の筋のエフェクトの入力 implode）を出す長さ "
          "(秒。0 で出さない)",
          HIKARI::Range(0.0f, 0.5f),
          HIKARI::Tip("資産 SerpentAbsorbStreaks の層 Implode Dark／Implode Pale が、この間だけ出る（入力 implode × "
                      "層の出る数）。長くすると筋の殻が厚くなり、二重に見える。出る所・速さは層で調整する。"))
    FIELD(float, fluidAbsorbImplodeAmount, 1.0f, "…その間の入力 implode の値（飛び込む筋の数の倍率）",
          HIKARI::Range(0.0f, 4.0f))
    NOTE("締めの演出で、大蛇がひょうたんへ吸い込まれる間の煙です。体の煙の源は、口へ続く渦の道を体と一緒に滑り、"
         "口では「口で煙を食べる源」が実際に煙を消します。煙を力で遠くから運ぶことはしません：口の吸い込み・引き・"
         "回しは、口の近くの煙の流れを見せるための物で、強くしすぎると煙が域の外へ飛びます。体から離れた所の流れは、"
         "煙の筋（体の面から口へ、巻きながら飛ぶ煙の点）で見せます。色・濃さ・消える速さは、域の資産"
         "（SerpentAbsorbField）で調整します。")

    FIELD(int, absorbBoltCount, 4, "引くたびに、体からひょうたんの口へ走る雷の数（0 で出さない）", HIKARI::Range(0, 6),
          HIKARI::Group("吸い込みの雷"),
          HIKARI::Tip("捕まえる所と、引き（Serpent.absorbYanks）が始まるたびに出る。口で放電が弾け、落ちた瞬間の効果"
                      "（boltStrikeEffect）が口と体の上に出る。"))
    FIELD(float, absorbBoltNear, 14.0f, "…いちばん近い雷が出る所（体の、口の側の端からの長さ m）",
          HIKARI::Range(0.0f, 200.0f))
    FIELD(float, absorbBoltFar, 70.0f, "…いちばん遠い雷が出る所（体の、口の側の端からの長さ m）",
          HIKARI::Range(0.0f, 300.0f))
    FIELD(float, absorbBoltGain, 1.2f, "…雷の太さと明るさ（雷に対する倍率）", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, absorbBoltBurst, 6.0f, "…口で弾ける放電の大きさ (m)", HIKARI::Range(0.5f, 40.0f))
    FIELD(float, absorbBoltStagger, 0.05f, "…1 本ごとの遅れ (秒)", HIKARI::Range(0.0f, 0.5f))
    FIELD(float, absorbBoltTrigger, 0.12f, "引きが始まったと見る、引きの強さ（Serpent の absorbSurge。0〜1）",
          HIKARI::Range(0.01f, 0.9f))
    FIELD(HIKARI::Color3, lookEyeColor, (HIKARI::Color3{1.0f, 0.3f, 0.05f}), "目の光の色", HIKARI::Group("目"))
    FIELD(float, lookEyeIntensity, 7.0f, "目の光の強さ（画面の白が 1。0 で目を出さない）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, lookEyeSize, 0.085f, "目の細い方の大きさ (頭の半径に対する倍率)", HIKARI::Range(0.02f, 1.0f))
    FIELD(float, lookEyeStretch, 2.6f, "目の細長さ（長い方 ÷ 細い方）", HIKARI::Range(1.0f, 6.0f))
    FIELD(float, lookEyeSlant, 0.5f, "目のつり上がり（0 で水平。大きいほど外側が上がる）", HIKARI::Range(-1.5f, 1.5f))
    FIELD(float, lookEyeForward, 0.35f, "目の位置：頭の中心から前へ (頭の半径に対する倍率)", HIKARI::Range(-2.0f, 2.0f))
    FIELD(float, lookEyeSide, 0.42f, "目の位置：左右へ (頭の半径に対する倍率)", HIKARI::Range(0.0f, 1.5f))
    FIELD(float, lookEyeHeight, 0.3f, "目の位置：上へ (頭の半径に対する倍率)", HIKARI::Range(-1.5f, 1.5f))
    FIELD(float, lookEyeSocket, 0.7f, "目の窪みの広がり（大きいほど、斜めからも目が見える）", HIKARI::Range(0.1f, 2.0f))
    FIELD(float, lookEyeRoar, 1.3f, "吠えた時に目が強く光る分（倍率に足す）", HIKARI::Range(0.0f, 8.0f))

    FIELD(HIKARI::Color3, lookGlowColor, (HIKARI::Color3{0.5f, 0.68f, 1.0f}), "体の中の光（雷）の色",
          HIKARI::Group("体の中の雷"))
    FIELD(float, lookGlowIntensity, 5.0f, "体の中の光の強さ（画面の白が 1）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, lookFlashIdle, 0.05f, "溜めていない時に閃く割合（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookFlashCharged, 0.7f, "雷を溜めきった時に閃く割合（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookFlashRate, 14.0f, "またたく速さ（回/秒）", HIKARI::Range(1.0f, 60.0f))
    FIELD(float, lookGlowSpacing, 9.0f, "閃く所の間隔 (m)", HIKARI::Range(2.0f, 120.0f))
    FIELD(float, lookGlowSpeed, 0.6f, "閃く所が頭へ走る速さ（間隔/秒）", HIKARI::Range(-8.0f, 8.0f))

    FIELD(float, lookSunScale, 1.5f, "太陽の光の受け方（倍率）", HIKARI::Group("光の受け方"), HIKARI::Range(0.0f, 8.0f))
    FIELD(float, lookSkyScale, 0.8f, "空の光の受け方（倍率）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, lookShadow, 3.0f, "自分の影の濃さ（大きいほど太陽の反対側が暗い）", HIKARI::Range(0.0f, 6.0f))
    FIELD(float, lookLocalLight, 1.0f, "雷などの光の受け方（倍率）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, lookFogAmount, 0.0f,
          "場の霧の掛かり方（0 で掛けない。1 で他の物と同じ。小さいほど遠くでも黒く見える）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, lookSeaHeight, 3345.0f, "これより下の体を見せない高さ (m。雲海の面)", HIKARI::Range(-100000.0f, 100000.0f))
    FIELD(float, lookSeaFade, 20.0f, "見せない高さの上で薄れていく幅 (m)", HIKARI::Range(0.1f, 400.0f))
    FIELD(float, lookChaseNearFade, 18.0f, "追跡戦：カメラからこの距離より近い煙を薄くする (m。0 で掛けない)",
          HIKARI::Range(0.0f, 120.0f),
          HIKARI::Tip("体のそばを飛ぶ時に、黒い煙が画面を塞がないようにする。この距離で元の濃さ、その 1/4 より近くは"
                      "見えない。入りの演出の間（頭に寄る画がある）は掛けない。"))

    FIELD(HIKARI::Color3, mistColor, (HIKARI::Color3{0.035f, 0.035f, 0.045f}), "霧の塊の色（黒い霧）",
          HIKARI::Group("吐き出す霧の塊"))
    FIELD(float, mistDensity, 2.4f, "霧の塊の濃さ", HIKARI::Range(0.05f, 8.0f))
    FIELD(float, mistRadiusScale, 1.0f, "霧の塊の太さ（規則の半径に掛ける倍率。当たりは変わらない）",
          HIKARI::Range(0.2f, 4.0f))
    FIELD(float, mistTrail, 3.2f, "霧の塊が後ろへ引く尾の長さ (半径に対する倍率)", HIKARI::Range(1.0f, 12.0f))
    FIELD(HIKARI::Color3, mistGlowColor, (HIKARI::Color3{0.5f, 0.32f, 1.0f}), "霧の塊の中の光の色")
    FIELD(float, mistGlowIntensity, 1.2f, "霧の塊の中の光の強さ（画面の白が 1。0 で出さない）",
          HIKARI::Range(0.0f, 16.0f))
    FIELD(float, mistBurstSeconds, 0.35f, "当たって弾ける時に広がって消える長さ (秒)", HIKARI::Range(0.05f, 3.0f))
    FIELD(float, mistFadeSeconds, 0.6f, "当たらずに薄れて消える長さ (秒)", HIKARI::Range(0.05f, 5.0f))
    FIELD(HIKARI::VfxAsset, mistFieldEffect, {},
          "霧の塊を流体の煙で見せる域（SerpentMistField：プレイヤーに付いて動く。空なら、煙の管の塊だけで見せる）",
          HIKARI::Tip("域の中に入った霧の塊は、尾を引く黒い流体の煙の玉になります（域の外では、今までの煙の管の塊）。"
                      "域は場の霧と同じ通り道で受けるので、吸い込むと、塊の煙が本当にひょうたんの口へ流れます。"
                      "煙の色・濃さ・消える速さ・中の光の色は、域の資産で調整します。"))
    FIELD(HIKARI::Vec3, mistFieldSize, (HIKARI::Vec3{64.0f, 40.0f, 64.0f}),
          "…域の大きさ (m。資産の域の大きさと同じにする)")
    FIELD(float, mistFieldAhead, 0.35f, "…域の中心を、プレイヤーの進む先へ寄せる秒（速さ × この秒だけ前）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(float, mistFieldEdge, 8.0f, "…面からこの距離の内側で、流体の煙へ切り替える (m)", HIKARI::Range(1.0f, 30.0f))
    FIELD(float, mistFluidRadius, 0.9f, "…煙を入れる球の半径（塊の半径に対する倍率）", HIKARI::Range(0.2f, 2.0f))
    FIELD(float, mistFluidDensity, 9.0f, "…塊が通った所に置く煙の濃さ", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, mistFluidCore, 0.4f, "…中の光る芯の半径（塊の半径に対する倍率。0 で出さない）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(float, mistFluidCoreHeat, 5.0f, "…芯の温度（域の資産の光り始める温度より上で光る）",
          HIKARI::Range(0.0f, 10.0f))
    FIELD(float, mistFluidBurstPush, 16.0f, "…当たって弾けた時に、煙を外へ押す速さ (m/秒)", HIKARI::Range(0.0f, 80.0f))

    FIELD(HIKARI::Color3, boltColor, (HIKARI::Color3{0.66f, 0.6f, 1.0f}), "雷の色", HIKARI::Group("雷"))
    FIELD(float, boltIntensity, 26.0f, "落ちた瞬間の雷の明るさ（画面の白が 1。入りの演出の雷と、追い付いた時の雷）",
          HIKARI::Range(0.0f, 64.0f))
    FIELD(float, boltWidth, 0.2f, "落ちた瞬間の雷の芯の幅の半分 (m)", HIKARI::Range(0.01f, 2.0f))
    FIELD(float, boltLeaderIntensity, 3.0f, "予兆（先駆けの放電）の明るさ（画面の白が 1）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, boltLeaderWidth, 0.05f, "予兆の芯の幅の半分 (m)", HIKARI::Range(0.005f, 1.0f))
    FIELD(float, boltJag, 0.085f, "雷の折れ曲がりの大きさ（長さに対する割合）", HIKARI::Range(0.0f, 0.4f))
    FIELD(float, boltHalo, 6.0f, "光のにじみの幅（芯の幅の何倍か）", HIKARI::Range(1.0f, 40.0f))
    FIELD(float, boltHaloStrength, 0.3f, "光のにじみの強さ", HIKARI::Range(0.0f, 2.0f))
    FIELD(int, boltBranches, 7, "落ちた瞬間の枝の数", HIKARI::Range(0, 10))
    FIELD(float, boltLineJagMeters, 1.0f,
          "追跡戦の雷（道を横切る長い線）：折れ曲がりの大きさ (m。列・段が読める細かさ)", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, boltLineLeaderWidth, 0.1f, "追跡戦の雷：予兆の線の芯の幅の半分 (m)", HIKARI::Range(0.005f, 1.0f))
    FIELD(float, boltLineLeaderIntensity, 1.1f, "追跡戦の雷：予兆の線の明るさ（落ちる直前。画面の白が 1）",
          HIKARI::Range(0.0f, 64.0f))
    FIELD(float, boltLineLeaderStart, 0.25f, "追跡戦の雷：予兆の線の、出た瞬間の明るさ（落ちる直前に対する割合）",
          HIKARI::Range(0.0f, 1.0f))
    FIELD(
        float, boltLineIntensity, 9.0f, "追跡戦の雷：落ちた瞬間の明るさ（画面の白が 1）", HIKARI::Range(0.0f, 64.0f),
        HIKARI::Tip("追跡戦の雷は、プレイヤーのすぐそばを何本も通ります。上げすぎると、画面を白く塗りつぶして、芯と枝の"
                    "形が見えなくなります。"))
    FIELD(int, boltLineBranches, 5, "追跡戦の雷：落ちた瞬間の枝の数", HIKARI::Range(0, 10))
    FIELD(float, boltLineSheathWidth, 1.9f, "追跡戦の雷：予兆の「帯電した帯」の半分の幅 (m。当たる幅の目安にする)",
          HIKARI::Range(0.1f, 8.0f),
          HIKARI::Tip("雷が落ちる前から、落ちる線のまわりに淡い光の帯が見えます。当たる幅（規則の boltHalfWidth・"
                      "boltHalfHeight）より少し狭くすると、帯の外へ出れば確かに外れます。"))
    FIELD(float, boltLineSheathIntensity, 0.4f, "追跡戦の雷：帯電した帯の明るさ（落ちる直前。画面の白が 1）",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(int, boltLineCrackles, 6, "追跡戦の雷：予兆の間、線のまわりで弾ける火花の数（落ちる直前）",
          HIKARI::Range(0, 12))
    FIELD(float, boltLineCrackleReach, 2.6f, "追跡戦の雷：予兆の火花が線から伸びる長さ (m)", HIKARI::Range(0.2f, 10.0f))
    FIELD(float, boltLineFlashWidth, 2.3f, "追跡戦の雷：落ちた瞬間に線ぜんたいが光る帯の半分の幅 (m)",
          HIKARI::Range(0.1f, 12.0f))
    FIELD(float, boltLineFlashIntensity, 0.28f, "追跡戦の雷：落ちた瞬間に線ぜんたいが光る帯の明るさ（画面の白が 1）",
          HIKARI::Range(0.0f, 16.0f))
    FIELD(float, boltLineShakeScale, 0.45f, "追跡戦の雷：カメラの揺れの倍率（何本も続けて落ちるので弱める）",
          HIKARI::Range(0.0f, 2.0f))
    FIELD(HIKARI::VfxAsset, boltStrikeEffect, (HIKARI::VfxAsset{"a164a5a4a92c96785088782bf8dc3ddf"}),
          "落ちた瞬間に出す一度きりのエフェクト（SerpentBoltStrike：閃光・まわりを照らす光・画面の衝撃・火花）")
    FIELD(float, boltStrikeScale, 1.0f, "…落ちた所に出す大きさ（0 で出さない。追跡戦の雷では出さない）",
          HIKARI::Range(0.0f, 8.0f),
          HIKARI::Tip("追跡戦の雷は空を横切る線で、落ちる所が無いので出しません（プレイヤーのそばで光らせると、灯りが"
                      "筋斗雲と空気を照らして、画面ぜんたいが白く飛びます）。"))
    FIELD(float, boltOriginScale, 0.45f, "…雷の出る所（体の上）に出す大きさ（0 で出さない）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, boltShake, 0.45f, "落ちた時のカメラの揺れ幅 (m。プレイヤーのすぐそばに落ちた時)", HIKARI::Range(0.0f, 3.0f))
    FIELD(float, boltShakeRange, 70.0f, "…これより遠くに落ちた雷では揺らさない (m)", HIKARI::Range(1.0f, 500.0f))
    FIELD(int, boltShakeFrames, 26, "…揺れの長さ (F)", HIKARI::Range(1, 120))
    FIELD(float, boltShakeFrequency, 26.0f, "…揺れの速さ (Hz)", HIKARI::Range(1.0f, 60.0f))
    FIELD(float, boltShakeFov, 2.5f, "…視野角の広がり (度。すぐそばに落ちた時)", HIKARI::Range(0.0f, 20.0f))

    FIELD(HIKARI::Color3, showTracerColor, (HIKARI::Color3{1.0f, 0.8f, 0.5f}), "最後の一発の光の筋の色",
          HIKARI::Group("入りの演出の見た目"))
    FIELD(float, showTracerIntensity, 14.0f, "光の筋の明るさ（画面の白が 1。0 で出さない）", HIKARI::Range(0.0f, 64.0f))
    FIELD(float, showTracerWidth, 0.1f, "光の筋の芯の幅の半分 (m)", HIKARI::Range(0.01f, 1.0f))
    FIELD(float, showTracerLength, 0.45f, "光の筋が後ろへ引く長さ（飛ぶ道のりに対する割合）", HIKARI::Range(0.05f, 1.0f))
    FIELD(HIKARI::Color3, showSplashColor, (HIKARI::Color3{0.92f, 0.93f, 1.0f}), "雲海を破る所の雲のしぶきの色")
    FIELD(float, showSplashDensity, 1.3f, "雲のしぶきの濃さ（0 で出さない）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, showSplashLight, 1.7f, "雲のしぶきの光の受け方（体の煙に対する倍率。大きいほど白い）", HIKARI::Range(0.2f, 6.0f))
    FIELD(float, showSplashRadius, 5.0f, "雲のしぶきの塊の半径 (m)", HIKARI::Range(0.5f, 20.0f))
    FIELD(float, showCrownReach, 120.0f, "破った瞬間に、雲が柱のまわりに噴き上がる長さ (m。崖の縁を越えると島からも見える)",
          HIKARI::Range(2.0f, 200.0f))
    FIELD(float, showCrownSeconds, 2.8f, "破った瞬間の雲が噴き上がって消える長さ (秒)", HIKARI::Range(0.3f, 8.0f))
    FIELD(float, showSplashReach, 24.0f, "その後、根元で湧き続ける雲が噴き上がる長さ (m)", HIKARI::Range(2.0f, 80.0f))
    FIELD(float, showSplashSeconds, 1.9f, "根元で湧く雲の塊 1 つが広がって消える長さ (秒)", HIKARI::Range(0.3f, 6.0f))
    FIELD(float, showArcPeriod, 2.4f, "回っている間に体から放電が走る間隔 (秒。0 で出さない)",
          HIKARI::Range(0.0f, 8.0f))
    FIELD(float, showArcReach, 20.0f, "体から走る放電の長さ (m)", HIKARI::Range(2.0f, 80.0f))
    FIELD(float, showArcGain, 0.4f, "体から走る放電の太さと明るさ（雷に対する倍率）", HIKARI::Range(0.05f, 2.0f))
    FIELD(int, showRoarBolts, 3, "吠えた時に体から落ちる雷の数（0 で出さない）", HIKARI::Range(0, 6))
    FIELD(float, showRoarReach, 42.0f, "吠えた時の雷の長さ (m)", HIKARI::Range(5.0f, 120.0f))
    FIELD(float, showRoarGain, 0.7f, "吠えた時の雷の太さと明るさ（雷に対する倍率）", HIKARI::Range(0.05f, 2.0f))
    FIELD(int, showBoltCount, 4, "回っている間の雷（演出の拍 Final.Bolt）の数（0 で出さない）", HIKARI::Range(0, 6),
          HIKARI::Tip(
              "頭の後ろ 14 m から 10 m おきの体から、少しずつ遅らせて落ちる。落とす時刻は演出の資産の拍で決める。"))
    FIELD(float, showBoltReach, 50.0f, "回っている間の雷の長さ (m)", HIKARI::Range(5.0f, 120.0f))
    FIELD(float, showBoltGain, 0.9f, "回っている間の雷の太さと明るさ（雷に対する倍率）", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, showBoltDown, 1.0f, "回っている間の雷の下への寄せ（0 で体から外へ。大きいほど真下へ）",
          HIKARI::Range(0.0f, 4.0f), HIKARI::Tip("吠えた時の雷は 0.55。"))
    NOTE("入りの演出の間（大蛇が決まった道筋をたどっている間）だけの見た目です。当たりはありません。追跡戦の雷と霧は"
         "上の「雷」「吐き出す霧の塊」で調整します。")

    FIELD(int, previewMode, 0, "確認用の動き（0 無し／1 場の上を回る／2 崖の下から噴き上がる／3 回りながら雷と霧を出す）",
          HIKARI::Group("確認用", false), HIKARI::Range(0, 3))
    FIELD(float, previewSpeed, 24.0f, "確認用の動き：速さ (m/秒)", HIKARI::Range(0.0f, 80.0f))
    FIELD(float, previewRadius, 3.2f, "確認用の動き：体の半径 (m)", HIKARI::Range(0.2f, 20.0f))
    FIELD(float, previewLength, 90.0f, "確認用の動き：体の長さ (m)", HIKARI::Range(2.0f, 140.0f))
    FIELD(float, previewCharge, 0.0f, "確認用の動き：雷を溜めている強さ（0〜1）", HIKARI::Range(0.0f, 1.0f))
    FIELD(HIKARI::Vec3, previewCenter, (HIKARI::Vec3{0.0f, 3428.0f, 0.0f}), "確認用の動き：回る中心・噴き上がる所")
    FIELD(float, previewOrbit, 34.0f, "確認用の動き：回る半径 (m)", HIKARI::Range(2.0f, 400.0f))
    NOTE("確認用の動きは、規則の部品が無くても体の見た目を確かめるためのものです。ふだんは 0 にします。")

    SerpentLookState state;
};

} // namespace Project_TD2_2
