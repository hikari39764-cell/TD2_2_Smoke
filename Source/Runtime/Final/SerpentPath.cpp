#include "SerpentPath.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

#include "HIKARI/Project/ProjectDataView.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2::SerpentPath {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 表が読めない時に回る輪の中心（舞台の空間。崖の外の、縁より少し上）。
constexpr Vec3 kFallbackCenter{0.0f, 20.0f, -40.0f};

class TextSink final : public HIKARI::IProjectDataTextSink {
public:
    void Receive(const HIKARI::ProjectDataReadResult& result, std::string_view utf8Text) override {
        ok = result.Succeeded();
        text.assign(utf8Text.data(), utf8Text.size());
    }
    bool ok = false;
    std::string text;
};

// 1 行の 4 つの数（t,x,y,z）。数でない行（見出し）は false。
bool ParseRow(std::string_view line, float values[4]) {
    std::string row(line);
    const char* cursor = row.c_str();
    for (int i = 0; i < 4; ++i) {
        char* end = nullptr;
        values[i] = std::strtof(cursor, &end);
        if (end == cursor || !std::isfinite(values[i]))
            return false;
        cursor = end;
        while (*cursor == ',' || *cursor == ' ' || *cursor == '\t')
            ++cursor;
    }
    return true;
}

void ParseTable(const std::string& text, SerpentShowPath& path) {
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        std::string_view line(text.data() + start, end - start);
        start = end + 1;
        float v[4]{};
        if (!ParseRow(line, v))
            continue;
        // 時刻は増えて行く行だけを使う。
        if (!path.times.empty() && v[0] <= path.times.back())
            continue;
        path.times.push_back(v[0]);
        path.points.push_back({v[1], v[2], v[3]});
    }
}

// 行ごとの速度：前後の行の差（端は隣の行との差）。
void BuildVelocities(SerpentShowPath& path) {
    const size_t n = path.points.size();
    path.velocities.assign(n, Vec3{});
    for (size_t i = 0; i < n; ++i) {
        const size_t a = i == 0 ? 0 : i - 1;
        const size_t b = i + 1 < n ? i + 1 : n - 1;
        const float span = path.times[b] - path.times[a];
        if (span > 0.0f)
            path.velocities[i] = VectorMath::Scale(VectorMath::Difference(path.points[b], path.points[a]), 1.0f / span);
    }
}

Vec3 StageToWorld(const Serpent& serpent, Vec3 local) {
    return VectorMath::Add(serpent.stageOrigin, VectorMath::RotateY(local, serpent.stageYaw));
}

// 舞台の空間での、表の道筋の点。
Sample LocalAt(const SerpentShowPath& path, float seconds) {
    const size_t n = path.points.size();
    if (seconds <= path.times.front())
        return {path.points.front(), path.velocities.front()};
    if (seconds >= path.times.back()) {
        // 表の終わりの後：最後の 2 行の向きと速さで、まっすぐ進み続ける。
        const float span = path.times[n - 1] - path.times[n - 2];
        const Vec3 velocity =
            VectorMath::Scale(VectorMath::Difference(path.points[n - 1], path.points[n - 2]), 1.0f / span);
        return {VectorMath::Add(path.points[n - 1], VectorMath::Scale(velocity, seconds - path.times[n - 1])),
                velocity};
    }
    const size_t b =
        static_cast<size_t>(std::upper_bound(path.times.begin(), path.times.end(), seconds) - path.times.begin());
    const size_t a = b - 1;
    const float t = (seconds - path.times[a]) / (path.times[b] - path.times[a]);
    return {VectorMath::Lerp(path.points[a], path.points[b], t),
            VectorMath::Lerp(path.velocities[a], path.velocities[b], t)};
}

Sample FallbackAt(const Serpent& serpent, float seconds) {
    const float radius = std::max(1.0f, serpent.fallbackCircleRadius);
    const float omega = std::max(0.1f, serpent.fallbackCircleSpeed) / radius;
    const float angle = omega * seconds;
    const Vec3 local = VectorMath::Add(kFallbackCenter, {std::sin(angle) * radius, 0.0f, std::cos(angle) * radius});
    const Vec3 velocity{std::cos(angle) * radius * omega, 0.0f, -std::sin(angle) * radius * omega};
    return {local, velocity};
}

} // namespace

bool Load(HIKARI::WorldView& world, Serpent& serpent, uint64_t tick) {
    SerpentShowPath& path = serpent.path;
    path = {};
    path.tried = true;
    TextSink sink;
    if (!serpent.showPathFile.empty())
        world.GetProjectData().ReadText(serpent.showPathFile, sink);
    if (sink.ok)
        ParseTable(sink.text, path);
    path.loaded = path.points.size() >= 2;
    if (!path.loaded) {
        path = {};
        path.tried = true;
        GameLog::WarnBounded<256>("Serpent", "演出の道筋の表が読めません（Data/%s）。崖の外のその場で輪を回ります",
                                  serpent.showPathFile.c_str());
        return false;
    }
    BuildVelocities(path);
    GameLog::InfoBounded<200>("Serpent", "ShowPath tick=%llu rows=%zu seconds=%.3f file=%s",
                              static_cast<unsigned long long>(tick), path.points.size(),
                              static_cast<double>(path.times.back()), serpent.showPathFile.c_str());
    return true;
}

Sample At(const Serpent& serpent, float seconds) {
    const Sample local = serpent.path.loaded ? LocalAt(serpent.path, seconds) : FallbackAt(serpent, seconds);
    return {StageToWorld(serpent, local.position), VectorMath::RotateY(local.velocity, serpent.stageYaw)};
}

float EndSeconds(const Serpent& serpent) { return serpent.path.loaded ? serpent.path.times.back() : 0.0f; }

} // namespace Project_TD2_2::SerpentPath
