#pragma once

#include "HIKARI/Project/WorldView.h"
#include "SerpentBodyRender.h"
#include "SerpentLookComponent.h"
#include "SerpentTypes.h"

namespace Project_TD2_2 {

// 大蛇の状態から、描く物（煙の管・雷の折れ線）を作る。どれも out へ足していく（フレームの始めに out を空にする）。

// 体：背骨の点に沿った黒い煙の管と、目。
class SerpentBodyShape final {
public:
    // 見た目の時間を進める（フレームに 1 度。dt はゲームの時間）。
    static void Advance(SerpentLook& look, float dt);
    static void Build(const SerpentState& serpent, SerpentLook& look, SerpentBodyFrame& out);
};

// 白い煙の塊 1 つ：短い煙の管（direction へ頭、後ろへ尾）。
struct SerpentPuff {
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 direction{0.0f, 0.0f, 1.0f};
    // 煙の半径 (m) と、尾の長さ（半径に対する倍率）。
    float radius = 1.0f;
    float trail = 3.0f;
    // 現れ方（0〜1）。
    float presence = 1.0f;
    HIKARI::Color3 color{1.0f, 1.0f, 1.0f};
    float density = 1.0f;
    // 中の光（強さ 0 で出さない）と、閃く割合（0〜1）。
    HIKARI::Color3 glowColor{0.0f, 0.0f, 0.0f};
    float glowIntensity = 0.0f;
    float flashChance = 0.0f;
    // 太陽と空の光の受け方に掛ける倍率（白い雲は大きくする）。
    float lightScale = 1.0f;
    // 塊ごとに模様をずらす番号。
    uint32_t serial = 0;
};

// 吐き出す霧の塊：短い白い煙の管（進む向きへ頭、後ろへ尾）。
class SerpentMistShape final {
public:
    static void Build(const SerpentState& serpent, const SerpentLook& look, SerpentBodyFrame& out);
    // 塊を 1 つ足す。枠に収まらない・見えない時は足さずに false。
    static bool AddPuff(const SerpentPuff& puff, const SerpentLook& look, SerpentBodyFrame& out);
};

// 雷：予兆（体から落ちる所へ伸びる細い放電と、落ちる所に集まる火花）、落ちた瞬間（太い本線・枝・弾ける放電）、残る光。
class SerpentBoltShape final {
public:
    static void Build(const SerpentState& serpent, const SerpentLook& look, SerpentBodyFrame& out);
    // 雷を 1 本足す（段階は bolt.phase）。gain は、落ちた瞬間と残る光の幅と明るさの倍率。thin は、幅だけの倍率。
    static void Add(const SerpentBolt& bolt, const SerpentLook& look, float gain, SerpentBodyFrame& out,
                    float thin = 1.0f);
    // 光の折れ線を 1 本足す。幅 (m) と明るさ（lightTo は終わりの倍率）は、始めから終わりへ変える。
    static void AddLine(const HIKARI::GameProjectFloat3* points, size_t count, float widthFrom, float widthTo,
                        HIKARI::GameProjectFloat3 light, float lightTo, SerpentBodyFrame& out);
};

// 雷が落ちた瞬間の一度きりの効果：落ちた所と出る所の閃光・光・火花のエフェクトと、カメラの揺れ。
class SerpentBoltEffects final {
public:
    // フレームに 1 度。規則の雷（serpent.bolts）のうち、落ちた瞬間のものに効果を出し、カメラの揺れを進める。
    static void Step(HIKARI::WorldView& world, const SerpentState* serpent, SerpentLook& look, float dt);
    // 落ちた瞬間の雷 1 本に、まだ出していなければ効果を出す（演出の雷は、こちらを直接呼ぶ）。gain は大きさと揺れの倍率。
    static void Fire(HIKARI::WorldView& world, const SerpentBolt& bolt, SerpentLook& look, float gain,
                     bool arena = false);
};

struct FinalPhase;

// 第 3 段階の入りの演出だけの見た目：最後の一発の光の筋、大蛇が雲海を破る所の白い雲のしぶき、回っている間に体から
// 走る放電、吠えた時の雷。大蛇は、決まった道筋をたどっている間（Scripted）だけ。
class FinalShowShape final {
public:
    // フレームに 1 度。serpent・final は無ければ nullptr。
    static void Build(const SerpentState* serpent, const FinalPhase* final, SerpentLook& look, float dt,
                      SerpentBodyFrame& out);
};

// 確認用の動き（look.previewMode）で look.state.preview を進める。動かしていない時は false。
class SerpentPreview final {
public:
    static bool Step(SerpentLook& look, float dt);
};

} // namespace Project_TD2_2
