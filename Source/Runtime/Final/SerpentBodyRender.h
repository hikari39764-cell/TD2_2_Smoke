#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "HIKARI/Project/RenderSurface.h"

namespace Project_TD2_2 {

// 煙の管の輪の数の上限：体（頭の先から尾の先まで）と、霧の塊 1 つ。
inline constexpr size_t kSerpentRingCapacity = 160;
inline constexpr size_t kSerpentPuffRingCapacity = 24;
// 同時に描く管の数の上限（体 1 つ + 霧の塊と、目の光だけの短い管）。
inline constexpr size_t kSerpentPuffCapacity = 7;
inline constexpr size_t kSerpentTubeCapacity = 1 + kSerpentPuffCapacity;
inline constexpr size_t kSerpentRingPool = kSerpentRingCapacity + kSerpentPuffCapacity * kSerpentPuffRingCapacity;
// 雷の折れ線の点の数の上限（全部の雷を合わせて）。
inline constexpr size_t kSerpentBoltPointCapacity = 1536;

// 管の輪 1 つ（シェーダーの SerpentSegment の半分と同じ並び）。
struct SerpentBodyRing {
    float center[3]{};
    // 頭の先からの長さ (m)。
    float arc = 0.0f;
    // 尾へ向かう単位の向き。
    float tangent[3]{0.0f, 0.0f, 1.0f};
    // 煙の半径 (m)。
    float radius = 0.0f;
    // 軸に直角な、模様の基準の向き。
    float normal[3]{0.0f, 1.0f, 0.0f};
    // カメラからこの距離より近い煙を薄くする (m。0 は掛けない)。
    float nearFade = 0.0f;
};

// シェーダーの面の定数（128 バイト。SerpentBody.hlsl の並びと同じ）。
struct SerpentBodyConstants {
    float albedoDensity[4]{};
    float timeNoise[4]{};
    float shape[4]{};
    float glow[4]{};
    float eye[4]{};
    float fade[4]{};
    float light[4]{};
    float extra[4]{};
};

// シェーダーの値の置き場（インスタンス 0。SerpentBody.hlsl の説明と同じ並び）。
struct SerpentTubeValues {
    float eyeA[3]{};
    float fineShade = 0.0f;
    float eyeB[3]{};
    float formShade = 0.0f;
    float eyeFacingA[3]{0.0f, 0.0f, 1.0f};
    float eyeStretch = 1.0f;
    float eyeFacingB[3]{0.0f, 0.0f, 1.0f};
    float flashChance = 0.0f;
    float eyeAxisA[3]{1.0f, 0.0f, 0.0f};
    float flashRate = 0.0f;
    float eyeAxisB[3]{1.0f, 0.0f, 0.0f};
    float eyeWiden = 0.0f;
};

// 煙の管 1 本（輪は SerpentBodyFrame の rings の first から count 個）。
struct SerpentTube {
    size_t firstRing = 0;
    size_t ringCount = 0;
    SerpentBodyConstants constants{};
    SerpentTubeValues values{};
};

// 雷の折れ線の点 1 つ（SerpentBolt.hlsl の SerpentBoltPoint と同じ並び）。
struct SerpentBoltPoint {
    float position[3]{};
    // 芯の半分の幅 (m)。負の値は「芯の無い淡い帯」（絶対値が、帯の半分の幅）。
    float width = 0.0f;
    // 光の色 × 強さ（画面の白を 1 とした明るさ）。
    float light[3]{};
    // 次の点へつながる（1）・ここで切れる（0）。
    float linked = 0.0f;
};

// 1 フレームぶんの描く物（ゲームの側が作って渡す）。
struct SerpentBodyFrame {
    size_t tubeCount = 0;
    std::array<SerpentTube, kSerpentTubeCapacity> tubes{};
    size_t ringCount = 0;
    std::array<SerpentBodyRing, kSerpentRingPool> rings{};
    size_t boltPointCount = 0;
    std::array<SerpentBoltPoint, kSerpentBoltPointCapacity> boltPoints{};
    // 雷の帯の形（SerpentBolt.hlsl の gSerpentBoltShape）。
    float boltShape[4]{};

    bool HasWork() const { return tubeCount > 0 || boltPointCount >= 2; }
};

// 大蛇の煙（体・霧の塊）と雷を、エンジンのモジュールの面（不透明の後・深度を読む段）で描く。世界に 1 つ登録して使う。
// Submit はゲームの側、PrepareFrame・Record は描画の側から呼ばれる（間は鍵で守る）。
class SerpentBodyRender final : public HIKARI::IRenderSurfaceExtension {
public:
    // シェーダーのファイルの絶対パス（UTF-8）：煙の管と、雷の帯。空の間は描かない。
    void SetShaderPaths(std::string smokePathUtf8, std::string boltPathUtf8);
    void Submit(const SerpentBodyFrame& frame);
    void Hide();
    // 描く物が無くても、シェーダーを先に作っておく（初めて描くフレームで止まらないように）。
    void Warm();

    void PrepareFrame(HIKARI::IRenderSurfaceResources& resources) override;
    void Record(const HIKARI::RenderSurfaceView& view, HIKARI::IRenderSurfaceCommands& commands) override;
    bool HasDepthAwareWork() const override;
    void OnRenderResourcesLost() override;

private:
    // 煙のシェーダーのインスタンス 1 つ（輪 2 つ、または値の置き場）。
    struct Segment {
        SerpentBodyRing a;
        SerpentBodyRing b;
    };

    void RecordTube(const HIKARI::RenderSurfaceView& view, HIKARI::IRenderSurfaceCommands& commands,
                    const SerpentTube& tube);
    void RecordBolts(HIKARI::IRenderSurfaceCommands& commands);
    void RecordWarm(HIKARI::IRenderSurfaceCommands& commands);

    mutable std::mutex mutex_;
    SerpentBodyFrame submitted_{};
    std::string smokePath_;
    std::string boltPath_;
    // シェーダーのファイルを書いた時刻。描画の面は場面をまたいで使い回すので、同じパスのまま書き換えられた時も作り直す。
    std::int64_t smokeWritten_ = 0;
    std::int64_t boltWritten_ = 0;
    bool reload_ = false;
    bool warm_ = false;

    // ここから下は描画の側だけが触る。
    SerpentBodyFrame drawn_{};
    std::string drawnSmokePath_;
    std::string drawnBoltPath_;
    bool drawnWarm_ = false;
    // 先に作っておく描画：このフレームでするか、済ませたフレームの数（数フレーム続けてから止める）。
    bool warming_ = false;
    int warmFrames_ = 0;
    // 先に作っておく描画を終えた（ゲームの側が、描く段を頼むかどうかに使う）。
    std::atomic<bool> warmDone_{false};
    HIKARI::RenderSurfaceResourceId smokeProgram_ = 0u;
    HIKARI::RenderSurfaceResourceId boltProgram_ = 0u;
    HIKARI::RenderSurfaceResourceId noise_ = 0u;
    HIKARI::RenderSurfaceResourceId smokeIndices_ = 0u;
    HIKARI::RenderSurfaceResourceId boltIndices_ = 0u;
    bool resourcesFailed_ = false;
    bool drawFailureLogged_ = false;
    std::vector<Segment> segments_;
    std::vector<std::pair<float, uint32_t>> order_;
    std::vector<std::pair<float, uint32_t>> tubeOrder_;
};

} // namespace Project_TD2_2
