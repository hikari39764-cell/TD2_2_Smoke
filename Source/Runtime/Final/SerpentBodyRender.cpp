#include "SerpentBodyRender.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <system_error>

#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {

using HIKARI::RenderSurfaceResourceId;

// シェーダーの kSerpentColumns と同じ（管のまわりの分割）。
constexpr uint32_t kColumns = 16u;
// ノイズの箱：横・縦の画素と、奥行きの層の数（シェーダーの kSerpentNoiseLayers と同じ）。
constexpr uint32_t kNoiseSize = 64u;
constexpr uint32_t kNoiseLayers = 32u;

uint32_t Hash(uint32_t x, uint32_t y, uint32_t z, uint32_t seed) {
    uint32_t h = x * 0x8da6b343u ^ y * 0xd8163841u ^ z * 0xcb1ab31fu ^ seed * 0x9e3779b9u;
    h ^= h >> 15u;
    h *= 0x2c1b3c6du;
    h ^= h >> 12u;
    h *= 0x297a2d39u;
    h ^= h >> 15u;
    return h;
}

float Unit(uint32_t hash) { return static_cast<float>(hash >> 8u) / 16777215.0f; }

uint32_t Wrap(int value, int period) {
    const int wrapped = value % period;
    return static_cast<uint32_t>(wrapped < 0 ? wrapped + period : wrapped);
}

float Fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }

// 格子の点の勾配（12 本の稜の向き）と、点からの差の内積。
float Gradient(uint32_t hash, float x, float y, float z) {
    switch (hash % 12u) {
    case 0u: return x + y;
    case 1u: return -x + y;
    case 2u: return x - y;
    case 3u: return -x - y;
    case 4u: return x + z;
    case 5u: return -x + z;
    case 6u: return x - z;
    case 7u: return -x - z;
    case 8u: return y + z;
    case 9u: return -y + z;
    case 10u: return y - z;
    default: return -y - z;
    }
}

// 繰り返す勾配ノイズ（ほぼ -1〜1）。position は 0〜1 で一巡り、period は一巡りの中の格子の数。
float Perlin(float px, float py, float pz, int period, uint32_t seed) {
    const float x = px * static_cast<float>(period);
    const float y = py * static_cast<float>(period);
    const float z = pz * static_cast<float>(period);
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const int iz = static_cast<int>(std::floor(z));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float fz = z - static_cast<float>(iz);
    const float u = Fade(fx);
    const float v = Fade(fy);
    const float w = Fade(fz);
    float corners[8]{};
    for (int corner = 0; corner < 8; ++corner) {
        const int cx = corner & 1;
        const int cy = (corner >> 1) & 1;
        const int cz = (corner >> 2) & 1;
        const uint32_t hash = Hash(Wrap(ix + cx, period), Wrap(iy + cy, period), Wrap(iz + cz, period), seed);
        corners[corner] = Gradient(hash, fx - static_cast<float>(cx), fy - static_cast<float>(cy),
                                   fz - static_cast<float>(cz));
    }
    const float x00 = corners[0] + (corners[1] - corners[0]) * u;
    const float x10 = corners[2] + (corners[3] - corners[2]) * u;
    const float x01 = corners[4] + (corners[5] - corners[4]) * u;
    const float x11 = corners[6] + (corners[7] - corners[6]) * u;
    const float y0 = x00 + (x10 - x00) * v;
    const float y1 = x01 + (x11 - x01) * v;
    return y0 + (y1 - y0) * w;
}

// 繰り返す細胞ノイズ：一番近い点までの距離（0〜ほぼ 1）。
float Worley(float px, float py, float pz, int period, uint32_t seed) {
    const float x = px * static_cast<float>(period);
    const float y = py * static_cast<float>(period);
    const float z = pz * static_cast<float>(period);
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const int iz = static_cast<int>(std::floor(z));
    float nearest = 4.0f;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const uint32_t cx = Wrap(ix + dx, period);
                const uint32_t cy = Wrap(iy + dy, period);
                const uint32_t cz = Wrap(iz + dz, period);
                const float fx = static_cast<float>(ix + dx) + Unit(Hash(cx, cy, cz, seed)) - x;
                const float fy = static_cast<float>(iy + dy) + Unit(Hash(cx, cy, cz, seed + 17u)) - y;
                const float fz = static_cast<float>(iz + dz) + Unit(Hash(cx, cy, cz, seed + 31u)) - z;
                nearest = std::min(nearest, fx * fx + fy * fy + fz * fz);
            }
        }
    }
    return std::min(std::sqrt(nearest), 1.0f);
}

// 値を 0〜1 に引き伸ばす。
void Normalize(std::vector<float>& values) {
    float lowest = values.front();
    float highest = values.front();
    for (const float value : values) {
        lowest = std::min(lowest, value);
        highest = std::max(highest, value);
    }
    const float range = std::max(highest - lowest, 1.0e-5f);
    for (float& value : values)
        value = (value - lowest) / range;
}

// ノイズの箱を作って送る。低い層（もこもこの大きな塊）と細かい層（表面のこぶ）。
RenderSurfaceResourceId CreateNoise(HIKARI::IRenderSurfaceResources& resources) {
    const size_t voxels = static_cast<size_t>(kNoiseSize) * kNoiseSize * kNoiseLayers;
    std::vector<float> low(voxels);
    std::vector<float> high(voxels);
    for (uint32_t layer = 0u; layer < kNoiseLayers; ++layer) {
        const float z = (static_cast<float>(layer) + 0.5f) / static_cast<float>(kNoiseLayers);
        for (uint32_t row = 0u; row < kNoiseSize; ++row) {
            const float y = (static_cast<float>(row) + 0.5f) / static_cast<float>(kNoiseSize);
            for (uint32_t column = 0u; column < kNoiseSize; ++column) {
                const float x = (static_cast<float>(column) + 0.5f) / static_cast<float>(kNoiseSize);
                const size_t at = (static_cast<size_t>(layer) * kNoiseSize + row) * kNoiseSize + column;
                const float smooth = Perlin(x, y, z, 3, 11u) + Perlin(x, y, z, 6, 23u) * 0.5f +
                                     Perlin(x, y, z, 12, 37u) * 0.25f;
                const float puff = 1.0f - Worley(x, y, z, 4, 53u);
                low[at] = smooth * 0.45f + puff * 0.9f;
                high[at] = (1.0f - Worley(x, y, z, 6, 71u)) + (1.0f - Worley(x, y, z, 12, 89u)) * 0.5f +
                           Perlin(x, y, z, 8, 97u) * 0.3f;
            }
        }
    }
    Normalize(low);
    Normalize(high);

    HIKARI::RenderSurfaceTextureArrayDesc description{};
    description.width = kNoiseSize;
    description.height = kNoiseSize;
    description.layerCount = kNoiseLayers;
    description.mipCount = 1u;
    description.format = HIKARI::RenderSurfaceTextureFormat::R8G8B8A8Unorm;
    const RenderSurfaceResourceId texture = resources.CreateTextureArray(description);
    if (texture == 0u)
        return 0u;
    std::vector<uint8_t> pixels(static_cast<size_t>(kNoiseSize) * kNoiseSize * 4u);
    const auto pack = [](float value) {
        return static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    for (uint32_t layer = 0u; layer < kNoiseLayers; ++layer) {
        const uint32_t next = (layer + 1u) % kNoiseLayers;
        const size_t plane = static_cast<size_t>(kNoiseSize) * kNoiseSize;
        for (size_t at = 0; at < plane; ++at) {
            pixels[at * 4u + 0u] = pack(low[layer * plane + at]);
            pixels[at * 4u + 1u] = pack(low[next * plane + at]);
            pixels[at * 4u + 2u] = pack(high[layer * plane + at]);
            pixels[at * 4u + 3u] = pack(high[next * plane + at]);
        }
        HIKARI::RenderSurfaceTextureUpload upload{};
        upload.layer = layer;
        upload.width = kNoiseSize;
        upload.height = kNoiseSize;
        upload.rowPitchBytes = kNoiseSize * 4u;
        upload.pixels = pixels.data();
        if (!resources.UploadTexture(texture, upload)) {
            resources.Release(texture);
            return 0u;
        }
    }
    return texture;
}

// 節 1 つ（輪 2 つの面にはさまれた筒）の三角形の番号。頂点はシェーダーが番号から位置を作る：
// 側面の頭側の輪（分割 + 1）、側面の尾側の輪、頭側のふた（中心 + 輪）、尾側のふた（中心 + 輪）。
constexpr uint32_t kRingVertices = kColumns + 1u;
constexpr uint32_t kSegmentIndexCount = kColumns * 12u;

RenderSurfaceResourceId CreateIndices(HIKARI::IRenderSurfaceResources& resources) {
    std::array<uint16_t, kSegmentIndexCount> indices{};
    const auto at16 = [](uint32_t value) { return static_cast<uint16_t>(value); };
    const uint32_t headCap = kRingVertices * 2u;
    const uint32_t tailCap = headCap + kRingVertices + 1u;
    size_t at = 0;
    for (uint32_t column = 0u; column < kColumns; ++column) {
        // 側面。
        indices[at++] = at16(column);
        indices[at++] = at16(column + 1u);
        indices[at++] = at16(kRingVertices + column);
        indices[at++] = at16(column + 1u);
        indices[at++] = at16(kRingVertices + column + 1u);
        indices[at++] = at16(kRingVertices + column);
        // ふた（中心から輪へ）。
        indices[at++] = at16(headCap);
        indices[at++] = at16(headCap + 1u + column + 1u);
        indices[at++] = at16(headCap + 1u + column);
        indices[at++] = at16(tailCap);
        indices[at++] = at16(tailCap + 1u + column);
        indices[at++] = at16(tailCap + 1u + column + 1u);
    }
    return resources.CreateIndexBuffer(indices);
}

// 雷の帯 1 区間（四角）の三角形の番号。頂点はシェーダーが番号から位置を作る（0・1 が手前の点、2・3 が次の点）。
RenderSurfaceResourceId CreateBoltIndices(HIKARI::IRenderSurfaceResources& resources) {
    const std::array<uint16_t, 6> indices{0u, 1u, 2u, 1u, 3u, 2u};
    return resources.CreateIndexBuffer(indices);
}

// 先に作っておく描画を続けるフレームの数。
constexpr int kWarmFrames = 3;

float DistanceTo(const float point[3], const float camera[3]) {
    const float dx = point[0] - camera[0];
    const float dy = point[1] - camera[1];
    const float dz = point[2] - camera[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

} // namespace

static_assert(sizeof(SerpentBodyRing) == 48u, "SerpentBody.hlsl の輪の並びと合わせる");
static_assert(sizeof(SerpentTubeValues) == 96u, "SerpentBody.hlsl の値の置き場の並びと合わせる");
static_assert(sizeof(SerpentBodyConstants) == 128u, "SerpentBody.hlsl の定数の並びと合わせる");
static_assert(sizeof(SerpentBoltPoint) == 32u, "SerpentBolt.hlsl の点の並びと合わせる");

void SerpentBodyRender::SetShaderPaths(std::string smokePathUtf8, std::string boltPathUtf8) {
    // ファイルを書いた時刻（読めなければ 0）。
    const auto written = [](const std::string& pathUtf8) -> std::int64_t {
        std::error_code error;
        const auto time =
            std::filesystem::last_write_time(std::filesystem::path(std::u8string_view(
                                                 reinterpret_cast<const char8_t*>(pathUtf8.data()), pathUtf8.size())),
                                             error);
        return error ? 0 : static_cast<std::int64_t>(time.time_since_epoch().count());
    };
    const std::int64_t smokeWritten = written(smokePathUtf8);
    const std::int64_t boltWritten = written(boltPathUtf8);
    const std::scoped_lock lock(mutex_);
    if (smokePathUtf8 == smokePath_ && boltPathUtf8 == boltPath_ &&
        (smokeWritten != smokeWritten_ || boltWritten != boltWritten_))
        reload_ = true;
    smokePath_ = std::move(smokePathUtf8);
    boltPath_ = std::move(boltPathUtf8);
    smokeWritten_ = smokeWritten;
    boltWritten_ = boltWritten;
}

void SerpentBodyRender::Submit(const SerpentBodyFrame& frame) {
    const std::scoped_lock lock(mutex_);
    submitted_ = frame;
}

void SerpentBodyRender::Hide() {
    const std::scoped_lock lock(mutex_);
    submitted_.tubeCount = 0;
    submitted_.ringCount = 0;
    submitted_.boltPointCount = 0;
}

void SerpentBodyRender::Warm() {
    const std::scoped_lock lock(mutex_);
    warm_ = true;
}

void SerpentBodyRender::PrepareFrame(HIKARI::IRenderSurfaceResources& resources) {
    {
        const std::scoped_lock lock(mutex_);
        drawn_ = submitted_;
        drawnWarm_ = warm_;
        if (drawnSmokePath_ != smokePath_ || drawnBoltPath_ != boltPath_ || reload_) {
            // パスが変わったら（同じパスでもファイルが書き換えられたら）作り直す（古い番号は捨てる）。
            reload_ = false;
            if (smokeProgram_ != 0u)
                resources.Release(smokeProgram_);
            if (boltProgram_ != 0u)
                resources.Release(boltProgram_);
            smokeProgram_ = 0u;
            boltProgram_ = 0u;
            resourcesFailed_ = false;
            drawFailureLogged_ = false;
            warmFrames_ = 0;
            warmDone_.store(false);
            drawnSmokePath_ = smokePath_;
            drawnBoltPath_ = boltPath_;
        }
    }
    warming_ = drawnWarm_ && warmFrames_ < kWarmFrames;
    if ((!drawn_.HasWork() && !warming_) || drawnSmokePath_.empty() || drawnBoltPath_.empty() || resourcesFailed_)
        return;
    if (smokeProgram_ == 0u)
        smokeProgram_ = resources.CreateSurfaceProgram(drawnSmokePath_);
    if (boltProgram_ == 0u)
        boltProgram_ = resources.CreateSurfaceProgram(drawnBoltPath_);
    if (noise_ == 0u)
        noise_ = CreateNoise(resources);
    if (smokeIndices_ == 0u)
        smokeIndices_ = CreateIndices(resources);
    if (boltIndices_ == 0u)
        boltIndices_ = CreateBoltIndices(resources);
    if (smokeProgram_ == 0u || boltProgram_ == 0u || noise_ == 0u || smokeIndices_ == 0u || boltIndices_ == 0u) {
        resourcesFailed_ = true;
        GameLog::WarnBounded<512>("Serpent", "大蛇の描画の資源を作れません（シェーダー %s）", drawnSmokePath_.c_str());
        return;
    }
    if (warming_ && ++warmFrames_ >= kWarmFrames)
        warmDone_.store(true);
}

bool SerpentBodyRender::HasDepthAwareWork() const {
    const std::scoped_lock lock(mutex_);
    if (smokePath_.empty() || boltPath_.empty())
        return false;
    return submitted_.HasWork() || (warm_ && !warmDone_.load());
}

void SerpentBodyRender::OnRenderResourcesLost() {
    smokeProgram_ = 0u;
    boltProgram_ = 0u;
    noise_ = 0u;
    smokeIndices_ = 0u;
    boltIndices_ = 0u;
    resourcesFailed_ = false;
    drawFailureLogged_ = false;
    warmFrames_ = 0;
    warmDone_.store(false);
}

void SerpentBodyRender::Record(const HIKARI::RenderSurfaceView& view, HIKARI::IRenderSurfaceCommands& commands) {
    if (view.pass != HIKARI::RenderSurfacePass::DepthAware || smokeProgram_ == 0u || boltProgram_ == 0u ||
        noise_ == 0u || smokeIndices_ == 0u || boltIndices_ == 0u)
        return;
    if (!drawn_.HasWork()) {
        // 描く物が無い間に、形の無い物を数フレーム描いて、シェーダーを作らせておく。
        if (warming_)
            RecordWarm(commands);
        return;
    }
    // 奥の管から描く（深度へ書かないので、重なりは順番で決まる）。管の遠さは、一番近い輪で比べる。
    tubeOrder_.clear();
    for (size_t index = 0; index < drawn_.tubeCount; ++index) {
        const SerpentTube& tube = drawn_.tubes[index];
        if (tube.ringCount < 2 || tube.firstRing + tube.ringCount > drawn_.ringCount)
            continue;
        float nearest = 1.0e9f;
        for (size_t ring = 0; ring < tube.ringCount; ++ring)
            nearest = std::min(nearest, DistanceTo(drawn_.rings[tube.firstRing + ring].center, view.cameraPosition));
        tubeOrder_.emplace_back(nearest, static_cast<uint32_t>(index));
    }
    std::sort(tubeOrder_.begin(), tubeOrder_.end(),
              [](const auto& left, const auto& right) { return left.first > right.first; });
    for (const auto& entry : tubeOrder_)
        RecordTube(view, commands, drawn_.tubes[entry.second]);
    RecordBolts(commands);
}

void SerpentBodyRender::RecordTube(const HIKARI::RenderSurfaceView& view, HIKARI::IRenderSurfaceCommands& commands,
                                   const SerpentTube& tube) {
    const SerpentBodyRing* rings = drawn_.rings.data() + tube.firstRing;
    // 奥の節から描く。
    const size_t segmentCount = tube.ringCount - 1;
    order_.clear();
    order_.reserve(segmentCount);
    for (size_t index = 0; index < segmentCount; ++index) {
        const SerpentBodyRing& a = rings[index];
        const SerpentBodyRing& b = rings[index + 1];
        const float dx = (a.center[0] + b.center[0]) * 0.5f - view.cameraPosition[0];
        const float dy = (a.center[1] + b.center[1]) * 0.5f - view.cameraPosition[1];
        const float dz = (a.center[2] + b.center[2]) * 0.5f - view.cameraPosition[2];
        order_.emplace_back(dx * dx + dy * dy + dz * dz, static_cast<uint32_t>(index));
    }
    std::sort(order_.begin(), order_.end(), [](const auto& left, const auto& right) { return left.first > right.first; });

    // インスタンス 0 は値の置き場。
    segments_.resize(segmentCount + 1);
    std::memcpy(&segments_[0], &tube.values, sizeof(Segment));
    for (size_t slot = 0; slot < segmentCount; ++slot) {
        const uint32_t index = order_[slot].second;
        segments_[slot + 1].a = rings[index];
        segments_[slot + 1].b = rings[index + 1];
    }

    // 数える刻みは、カメラが管に近いほど細かくする（近くでは模様の細かい所まで見える）。管の中では同じ刻みに
    // そろえる（節の境目で点を分け合うため）。
    float nearest = 1.0e9f;
    float widest = 0.0f;
    for (size_t index = 0; index < tube.ringCount; ++index) {
        nearest = std::min(nearest, DistanceTo(rings[index].center, view.cameraPosition) - rings[index].radius);
        widest = std::max(widest, rings[index].radius);
    }
    SerpentBodyConstants constants = tube.constants;
    const float closeness = std::clamp((nearest - widest * 2.0f) / std::max(widest * 12.0f, 1.0f), 0.0f, 1.0f);
    constants.fade[3] *= 0.3f + 0.7f * closeness;

    HIKARI::RenderSurfaceDraw draw{};
    draw.program = smokeProgram_;
    draw.textures[0] = noise_;
    draw.indexBuffer = smokeIndices_;
    draw.indexCount = kSegmentIndexCount;
    draw.instances = segments_.data();
    draw.instanceStride = sizeof(Segment);
    draw.instanceCount = static_cast<uint32_t>(segments_.size());
    draw.constants = &constants;
    draw.constantBytes = sizeof(SerpentBodyConstants);
    if (!commands.Draw(draw) && !drawFailureLogged_) {
        drawFailureLogged_ = true;
        GameLog::WarnBounded<256>("Serpent", "大蛇の煙を描けません（シェーダーのコンパイルの失敗はエンジンのログに出ます）");
    }
}

void SerpentBodyRender::RecordBolts(HIKARI::IRenderSurfaceCommands& commands) {
    if (drawn_.boltPointCount < 2)
        return;
    HIKARI::RenderSurfaceDraw draw{};
    draw.program = boltProgram_;
    draw.indexBuffer = boltIndices_;
    draw.indexCount = 6u;
    draw.instances = drawn_.boltPoints.data();
    draw.instanceStride = sizeof(SerpentBoltPoint);
    draw.instanceCount = static_cast<uint32_t>(drawn_.boltPointCount);
    draw.constants = drawn_.boltShape;
    draw.constantBytes = sizeof(drawn_.boltShape);
    if (!commands.Draw(draw) && !drawFailureLogged_) {
        drawFailureLogged_ = true;
        GameLog::WarnBounded<256>("Serpent", "大蛇の雷を描けません（シェーダーのコンパイルの失敗はエンジンのログに出ます）");
    }
}

void SerpentBodyRender::RecordWarm(HIKARI::IRenderSurfaceCommands& commands) {
    // 大きさの無い節 1 つと、つながらない点 2 つ（画素は 1 つも出ない）。
    segments_.assign(2, Segment{});
    const SerpentBodyConstants constants{};
    HIKARI::RenderSurfaceDraw smoke{};
    smoke.program = smokeProgram_;
    smoke.textures[0] = noise_;
    smoke.indexBuffer = smokeIndices_;
    smoke.indexCount = kSegmentIndexCount;
    smoke.instances = segments_.data();
    smoke.instanceStride = sizeof(Segment);
    smoke.instanceCount = 2u;
    smoke.constants = &constants;
    smoke.constantBytes = sizeof(SerpentBodyConstants);
    const std::array<SerpentBoltPoint, 2> points{};
    const float shape[4]{1.0f, 0.0f, 0.0f, 0.0f};
    HIKARI::RenderSurfaceDraw bolt{};
    bolt.program = boltProgram_;
    bolt.indexBuffer = boltIndices_;
    bolt.indexCount = 6u;
    bolt.instances = points.data();
    bolt.instanceStride = sizeof(SerpentBoltPoint);
    bolt.instanceCount = 2u;
    bolt.constants = shape;
    bolt.constantBytes = sizeof(shape);
    if ((!commands.Draw(smoke) || !commands.Draw(bolt)) && !drawFailureLogged_) {
        drawFailureLogged_ = true;
        GameLog::WarnBounded<256>("Serpent", "大蛇のシェーダーを先に作れません（失敗の中身はエンジンのログに出ます）");
    }
}

} // namespace Project_TD2_2
