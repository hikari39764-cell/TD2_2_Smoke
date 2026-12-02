#include "BurnMap.h"

#include <algorithm>
#include <cmath>

#include "../Common/VectorMath.h"

namespace Project_TD2_2 {
namespace {

// 格子の一辺のセル数の上限。調整で極端に細かいセルを入れても、確保と走査が膨らみすぎないようにする。
constexpr int kMaxCellsPerSide = 1024;
// 割り算の丸め誤差の余裕。セル数がちょうど整数になる設定で 1 つ多く作らない・消す数が 1 つ少なくならないように。
constexpr float kRoundingSlack = 1e-4f;
using VectorMath::kPi;

bool Finite(HIKARI::GameProjectFloat3 point) {
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}

} // namespace

void BurnMap::Reset(HIKARI::GameProjectFloat3 center, float floorY, float fieldSize, float cellSize) {
    cells_.clear();
    candidates_.clear();
    width_ = height_ = 0;
    burningCells_ = 0;
    minX_ = minZ_ = 0;
    maxX_ = maxZ_ = -1;
    if (!Finite(center) || !std::isfinite(floorY) || !std::isfinite(fieldSize) || !std::isfinite(cellSize) ||
        fieldSize <= 0.0f || cellSize <= 0.0f)
        return;
    const int side =
        std::clamp(static_cast<int>(std::ceil(fieldSize / cellSize - kRoundingSlack)), 1, kMaxCellsPerSide);
    width_ = height_ = side;
    cellSize_ = cellSize;
    floorY_ = floorY;
    originX_ = center.x - static_cast<float>(side) * cellSize * 0.5f;
    originZ_ = center.z - static_cast<float>(side) * cellSize * 0.5f;
    cells_.assign(static_cast<size_t>(side) * static_cast<size_t>(side), 0.0f);
    candidates_.reserve(cells_.size());
}

bool BurnMap::CellRange(float minX, float maxX, float minZ, float maxZ, int& x0, int& x1, int& z0, int& z1) const {
    if (!IsReady())
        return false;
    // セル i の中心は origin + (i + 0.5) × cellSize。中心が [min, max] に入る i の範囲。
    x0 = std::max(0, static_cast<int>(std::ceil((minX - originX_) / cellSize_ - 0.5f)));
    x1 = std::min(width_ - 1, static_cast<int>(std::floor((maxX - originX_) / cellSize_ - 0.5f)));
    z0 = std::max(0, static_cast<int>(std::ceil((minZ - originZ_) / cellSize_ - 0.5f)));
    z1 = std::min(height_ - 1, static_cast<int>(std::floor((maxZ - originZ_) / cellSize_ - 0.5f)));
    return x0 <= x1 && z0 <= z1;
}

void BurnMap::Include(int ix, int iz) {
    ++burningCells_;
    if (minX_ > maxX_) {
        minX_ = maxX_ = ix;
        minZ_ = maxZ_ = iz;
        return;
    }
    minX_ = std::min(minX_, ix);
    maxX_ = std::max(maxX_, ix);
    minZ_ = std::min(minZ_, iz);
    maxZ_ = std::max(maxZ_, iz);
}

void BurnMap::Paint(int ix, int iz, float seconds) {
    float& cell = cells_[Index(ix, iz)];
    if (cell <= 0.0f)
        Include(ix, iz);
    cell = std::max(cell, seconds);
}

void BurnMap::PaintSegment(HIKARI::GameProjectFloat3 a, HIKARI::GameProjectFloat3 b, float width, float seconds) {
    if (!Finite(a) || !Finite(b) || !std::isfinite(width) || !std::isfinite(seconds) || width <= 0.0f ||
        seconds <= 0.0f)
        return;
    const float half = width * 0.5f;
    int x0, x1, z0, z1;
    if (!CellRange(std::min(a.x, b.x) - half, std::max(a.x, b.x) + half, std::min(a.z, b.z) - half,
                   std::max(a.z, b.z) + half, x0, x1, z0, z1))
        return;
    // 線分から幅の半分以内（端は丸い）。続けて塗る線分の継ぎ目に隙間ができない。
    const float abX = b.x - a.x, abZ = b.z - a.z;
    const float lengthSquared = abX * abX + abZ * abZ;
    for (int iz = z0; iz <= z1; ++iz) {
        for (int ix = x0; ix <= x1; ++ix) {
            const HIKARI::GameProjectFloat3 c = CellCenter(ix, iz);
            const float t = lengthSquared > 0.0f
                                ? VectorMath::Clamp01(((c.x - a.x) * abX + (c.z - a.z) * abZ) / lengthSquared)
                                : 0.0f;
            const float dx = c.x - (a.x + abX * t), dz = c.z - (a.z + abZ * t);
            if (dx * dx + dz * dz <= half * half)
                Paint(ix, iz, seconds);
        }
    }
}

void BurnMap::PaintRing(HIKARI::GameProjectFloat3 center, float radius, float width, float seconds) {
    if (!Finite(center) || !std::isfinite(radius) || !std::isfinite(width) || !std::isfinite(seconds) ||
        radius < 0.0f || width <= 0.0f || seconds <= 0.0f)
        return;
    const float outer = radius + width * 0.5f;
    const float inner = std::max(0.0f, radius - width * 0.5f);
    int x0, x1, z0, z1;
    if (!CellRange(center.x - outer, center.x + outer, center.z - outer, center.z + outer, x0, x1, z0, z1))
        return;
    for (int iz = z0; iz <= z1; ++iz) {
        for (int ix = x0; ix <= x1; ++ix) {
            const HIKARI::GameProjectFloat3 c = CellCenter(ix, iz);
            const float d2 = (c.x - center.x) * (c.x - center.x) + (c.z - center.z) * (c.z - center.z);
            if (d2 <= outer * outer && d2 >= inner * inner)
                Paint(ix, iz, seconds);
        }
    }
}

void BurnMap::PaintDisc(HIKARI::GameProjectFloat3 center, float radius, float seconds) {
    if (!Finite(center) || !std::isfinite(radius) || !std::isfinite(seconds) || radius <= 0.0f || seconds <= 0.0f)
        return;
    int x0, x1, z0, z1;
    if (!CellRange(center.x - radius, center.x + radius, center.z - radius, center.z + radius, x0, x1, z0, z1))
        return;
    for (int iz = z0; iz <= z1; ++iz) {
        for (int ix = x0; ix <= x1; ++ix) {
            const HIKARI::GameProjectFloat3 c = CellCenter(ix, iz);
            if ((c.x - center.x) * (c.x - center.x) + (c.z - center.z) * (c.z - center.z) <= radius * radius)
                Paint(ix, iz, seconds);
        }
    }
}

void BurnMap::RecomputeBounds() {
    const int oldMinX = minX_, oldMaxX = maxX_, oldMinZ = minZ_, oldMaxZ = maxZ_;
    minX_ = minZ_ = 0;
    maxX_ = maxZ_ = -1;
    burningCells_ = 0;
    for (int iz = oldMinZ; iz <= oldMaxZ; ++iz) {
        for (int ix = oldMinX; ix <= oldMaxX; ++ix) {
            if (cells_[Index(ix, iz)] > 0.0f)
                Include(ix, iz);
        }
    }
}

void BurnMap::Step(float dt) {
    if (burningCells_ == 0 || !std::isfinite(dt) || dt <= 0.0f)
        return;
    for (int iz = minZ_; iz <= maxZ_; ++iz) {
        for (int ix = minX_; ix <= maxX_; ++ix) {
            float& cell = cells_[Index(ix, iz)];
            if (cell > 0.0f)
                cell = std::max(0.0f, cell - dt);
        }
    }
    RecomputeBounds();
}

bool BurnMap::CellOf(HIKARI::GameProjectFloat3 point, int& ix, int& iz) const {
    if (!IsReady() || !Finite(point))
        return false;
    ix = static_cast<int>(std::floor((point.x - originX_) / cellSize_));
    iz = static_cast<int>(std::floor((point.z - originZ_) / cellSize_));
    return ix >= 0 && iz >= 0 && ix < width_ && iz < height_;
}

bool BurnMap::IsBurning(HIKARI::GameProjectFloat3 point) const {
    int ix = 0, iz = 0;
    return CellOf(point, ix, iz) && cells_[Index(ix, iz)] > 0.0f;
}

bool BurnMap::AnyBurningWithin(HIKARI::GameProjectFloat3 point, float radius) const {
    if (burningCells_ == 0 || !Finite(point) || !std::isfinite(radius) || radius < 0.0f)
        return false;
    // 円を囲む正方形に掛かるセルの番号（格子の外と、燃えている範囲の外は見ない）。
    const int x0 = std::max(minX_, static_cast<int>(std::floor((point.x - radius - originX_) / cellSize_)));
    const int x1 = std::min(maxX_, static_cast<int>(std::floor((point.x + radius - originX_) / cellSize_)));
    const int z0 = std::max(minZ_, static_cast<int>(std::floor((point.z - radius - originZ_) / cellSize_)));
    const int z1 = std::min(maxZ_, static_cast<int>(std::floor((point.z + radius - originZ_) / cellSize_)));
    for (int iz = z0; iz <= z1; ++iz) {
        for (int ix = x0; ix <= x1; ++ix) {
            if (cells_[Index(ix, iz)] <= 0.0f)
                continue;
            // セルの正方形の中で、円の中心に一番近い点までの距離。
            const float left = originX_ + static_cast<float>(ix) * cellSize_;
            const float bottom = originZ_ + static_cast<float>(iz) * cellSize_;
            const float dx = point.x - std::clamp(point.x, left, left + cellSize_);
            const float dz = point.z - std::clamp(point.z, bottom, bottom + cellSize_);
            if (dx * dx + dz * dz <= radius * radius)
                return true;
        }
    }
    return false;
}

float BurnMap::ClearFan(HIKARI::GameProjectFloat3 origin, HIKARI::GameProjectFloat3 forward, float range,
                        float halfAngleRadians, float nearRadius, float maxArea) {
    if (burningCells_ == 0 || !Finite(origin) || !Finite(forward) || !std::isfinite(range) ||
        !std::isfinite(halfAngleRadians) || !std::isfinite(nearRadius) || !std::isfinite(maxArea) || range <= 0.0f ||
        maxArea < CellArea())
        return 0.0f;
    const float forwardLength = std::hypot(forward.x, forward.z);
    if (forwardLength <= 0.0f)
        return 0.0f;
    const float fx = forward.x / forwardLength, fz = forward.z / forwardLength;
    const float minimumCos = std::cos(std::clamp(halfAngleRadians, 0.0f, kPi));
    int x0, x1, z0, z1;
    if (!CellRange(origin.x - range, origin.x + range, origin.z - range, origin.z + range, x0, x1, z0, z1))
        return 0.0f;
    // 燃えている範囲の外は見ない。
    x0 = std::max(x0, minX_);
    x1 = std::min(x1, maxX_);
    z0 = std::max(z0, minZ_);
    z1 = std::min(z1, maxZ_);
    candidates_.clear();
    for (int iz = z0; iz <= z1; ++iz) {
        for (int ix = x0; ix <= x1; ++ix) {
            const size_t index = Index(ix, iz);
            if (cells_[index] <= 0.0f)
                continue;
            const HIKARI::GameProjectFloat3 c = CellCenter(ix, iz);
            const float dx = c.x - origin.x, dz = c.z - origin.z;
            const float d2 = dx * dx + dz * dz;
            if (d2 > range * range)
                continue;
            const float distance = std::sqrt(d2);
            // 足元（nearRadius 以内）は向きを問わない。距離 0 のセルは向きが決まらないので、これも扇の中とみなす。
            if (distance > std::max(0.0f, nearRadius) && (dx * fx + dz * fz) / distance < minimumCos)
                continue;
            candidates_.push_back({d2, static_cast<uint32_t>(index)});
        }
    }
    std::sort(candidates_.begin(), candidates_.end(),
              [](const Candidate& a, const Candidate& b) { return a.distanceSquared < b.distanceSquared; });
    const size_t limit = static_cast<size_t>(std::floor(maxArea / CellArea() + kRoundingSlack));
    const size_t count = std::min(limit, candidates_.size());
    for (size_t k = 0; k < count; ++k)
        cells_[candidates_[k].index] = 0.0f;
    if (count > 0)
        RecomputeBounds();
    return static_cast<float>(count) * CellArea();
}

size_t BurnMap::GatherClusters(HIKARI::GameProjectFloat3 origin, float clusterSize, BurnCluster* out,
                               size_t capacity) const {
    if (burningCells_ == 0 || !Finite(origin) || !std::isfinite(clusterSize) || clusterSize <= 0.0f || out == nullptr ||
        capacity == 0)
        return 0;
    const int span = std::max(1, static_cast<int>(std::lround(clusterSize / cellSize_)));
    // セルの中心から角までの距離（団の半径に足す）。
    const float corner = cellSize_ * std::sqrt(0.5f);
    size_t found = 0;
    size_t kept = 0;
    // 燃えている範囲に掛かる升目だけを見る。
    for (int tz = minZ_ / span; tz <= maxZ_ / span; ++tz) {
        for (int tx = minX_ / span; tx <= maxX_ / span; ++tx) {
            BurnCluster cluster;
            cluster.x0 = tx * span;
            cluster.z0 = tz * span;
            cluster.x1 = std::min(width_ - 1, cluster.x0 + span - 1);
            cluster.z1 = std::min(height_ - 1, cluster.z0 + span - 1);
            const int x0 = std::max(cluster.x0, minX_), x1 = std::min(cluster.x1, maxX_);
            const int z0 = std::max(cluster.z0, minZ_), z1 = std::min(cluster.z1, maxZ_);
            float sumX = 0.0f, sumZ = 0.0f;
            int count = 0;
            for (int iz = z0; iz <= z1; ++iz) {
                for (int ix = x0; ix <= x1; ++ix) {
                    if (cells_[Index(ix, iz)] <= 0.0f)
                        continue;
                    const HIKARI::GameProjectFloat3 c = CellCenter(ix, iz);
                    sumX += c.x;
                    sumZ += c.z;
                    ++count;
                }
            }
            if (count == 0)
                continue;
            ++found;
            cluster.center = {sumX / static_cast<float>(count), floorY_, sumZ / static_cast<float>(count)};
            float farthest = 0.0f;
            for (int iz = z0; iz <= z1; ++iz) {
                for (int ix = x0; ix <= x1; ++ix) {
                    if (cells_[Index(ix, iz)] <= 0.0f)
                        continue;
                    const HIKARI::GameProjectFloat3 c = CellCenter(ix, iz);
                    farthest = std::max(farthest, std::hypot(c.x - cluster.center.x, c.z - cluster.center.z));
                }
            }
            cluster.radius = farthest + corner;
            cluster.area = static_cast<float>(count) * CellArea();
            cluster.distance = std::hypot(cluster.center.x - origin.x, cluster.center.z - origin.z);
            if (kept < capacity) {
                out[kept++] = cluster;
                continue;
            }
            // いっぱいなら、残した中で一番小さい（同じなら遠い）団と比べて、大きい方を残す。
            size_t smallest = 0;
            for (size_t k = 1; k < kept; ++k) {
                const BurnCluster& a = out[k];
                const BurnCluster& b = out[smallest];
                if (a.area < b.area || (a.area == b.area && a.distance > b.distance))
                    smallest = k;
            }
            const BurnCluster& weakest = out[smallest];
            if (cluster.area > weakest.area || (cluster.area == weakest.area && cluster.distance < weakest.distance))
                out[smallest] = cluster;
        }
    }
    return found;
}

float BurnMap::ClearCluster(const BurnCluster& cluster) {
    if (burningCells_ == 0 || !IsReady())
        return 0.0f;
    const int x0 = std::max(cluster.x0, minX_), x1 = std::min(cluster.x1, maxX_);
    const int z0 = std::max(cluster.z0, minZ_), z1 = std::min(cluster.z1, maxZ_);
    size_t count = 0;
    for (int iz = z0; iz <= z1; ++iz) {
        for (int ix = x0; ix <= x1; ++ix) {
            float& cell = cells_[Index(ix, iz)];
            if (cell > 0.0f) {
                cell = 0.0f;
                ++count;
            }
        }
    }
    if (count > 0)
        RecomputeBounds();
    return static_cast<float>(count) * CellArea();
}

HIKARI::GameProjectFloat3 BurnMap::CellCenter(int ix, int iz) const {
    return {originX_ + (static_cast<float>(ix) + 0.5f) * cellSize_, floorY_,
            originZ_ + (static_cast<float>(iz) + 0.5f) * cellSize_};
}

} // namespace Project_TD2_2
