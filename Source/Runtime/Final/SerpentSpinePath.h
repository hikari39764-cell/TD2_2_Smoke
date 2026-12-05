#pragma once

#include <algorithm>
#include <array>

#include "../Common/VectorMath.h"
#include "SerpentTypes.h"

namespace Project_TD2_2 {

// 大蛇の背骨の折れ線（始めの点 + 背骨の点）と、点までの長さ。煙の管・流体の煙・中の実体が、同じ線の上に物を置く。
struct SerpentSpinePath {
    std::array<VectorMath::Vec3, kSerpentSpineCapacity + 1> points{};
    std::array<float, kSerpentSpineCapacity + 1> arcs{};
    size_t count = 0;
    // 始めの点から最後の点までの長さ (m)。
    float total = 0.0f;

    // first を始めの点にして、背骨の点を続ける（近すぎる点は飛ばす）。
    static SerpentSpinePath Build(const SerpentState& serpent, VectorMath::Vec3 first) {
        SerpentSpinePath path;
        path.points[0] = first;
        path.count = 1;
        for (size_t index = 0; index < serpent.spineCount && path.count < path.points.size(); ++index)
            path.Append(serpent.spine[index].position);
        return path;
    }

    // 始めから from (m) までを切り落とした線（始めの点は、元の線の from の所）。
    SerpentSpinePath Trim(float from) const {
        if (count < 2 || from <= 0.0f)
            return *this;
        SerpentSpinePath path;
        path.points[0] = Straight(from);
        path.count = 1;
        for (size_t index = 1; index < count; ++index) {
            if (arcs[index] > from)
                path.Append(points[index]);
        }
        return path;
    }

    // 始めから arc (m) の点：点の間をまっすぐつなぐ。
    VectorMath::Vec3 Straight(float arc) const {
        if (count < 2)
            return points[0];
        const size_t index = Segment(arc);
        const float span = std::max(arcs[index + 1] - arcs[index], 1.0e-4f);
        return VectorMath::Lerp(points[index], points[index + 1], VectorMath::Clamp01((arc - arcs[index]) / span));
    }

    // 始めから arc (m) の点：隣の点を使ってなめらかにつなぐ。
    VectorMath::Vec3 Smooth(float arc) const {
        using namespace VectorMath;
        if (count == 0)
            return {};
        if (arc <= 0.0f || count == 1)
            return points[0];
        const size_t index = Segment(arc);
        const float span = std::max(arcs[index + 1] - arcs[index], 1.0e-4f);
        const float t = Clamp01((arc - arcs[index]) / span);
        const Vec3 p1 = points[index];
        const Vec3 p2 = points[index + 1];
        const Vec3 p0 = index > 0 ? points[index - 1] : Add(p1, Difference(p1, p2));
        const Vec3 p3 = index + 2 < count ? points[index + 2] : Add(p2, Difference(p2, p1));
        // 隣の区間の長さが大きく違うと行き過ぎるので、接線はこの区間の長さに揃える。
        const Vec3 m1 = Scale(Normalize(Difference(p2, p0), Difference(p2, p1)), span);
        const Vec3 m2 = Scale(Normalize(Difference(p3, p1), Difference(p2, p1)), span);
        const float t2 = t * t;
        const float t3 = t2 * t;
        const float h1 = 2.0f * t3 - 3.0f * t2 + 1.0f;
        const float h2 = t3 - 2.0f * t2 + t;
        const float h3 = -2.0f * t3 + 3.0f * t2;
        const float h4 = t3 - t2;
        return Add(Add(Scale(p1, h1), Scale(m1, h2)), Add(Scale(p2, h3), Scale(m2, h4)));
    }

    // 始めから arc (m) の所の、尾へ向かう向き（長さ 1。なめらかな線の前後 reach (m) から測る）。
    VectorMath::Vec3 Tangent(float arc, float reach, VectorMath::Vec3 fallback) const {
        const float from = std::max(arc - reach, 0.0f);
        const float to = std::min(arc + reach, total);
        return VectorMath::Normalize(VectorMath::Difference(Smooth(to), Smooth(from)), fallback);
    }

private:
    void Append(VectorMath::Vec3 point) {
        const float step = VectorMath::Length(VectorMath::Difference(point, points[count - 1]));
        if (step < 0.05f)
            return;
        points[count] = point;
        arcs[count] = arcs[count - 1] + step;
        total = arcs[count];
        ++count;
    }

    // arc (m) が入っている区間の始めの点の番号（count は 2 以上）。
    size_t Segment(float arc) const {
        size_t index = 0;
        while (index + 2 < count && arcs[index + 1] < arc)
            ++index;
        return index;
    }
};

} // namespace Project_TD2_2
