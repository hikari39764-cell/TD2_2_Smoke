#include "OpeningTable.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

#include "HIKARI/Project/ProjectDataView.h"
#include "../Boss/BossMath.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2::OpeningTable {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using Quat = HIKARI::GameProjectQuaternion;

// 表の列の数（時刻を含む）：t,px,py,pz,qx,qy,qz,qw。
constexpr size_t kTrackColumns = 8;
// 動く向きを測る時刻の幅 (秒)。
constexpr float kHeadingSpan = 1.0f / FixedTick::kPerSecond;
// これより動きが小さい時は、止まっているとみなす (m)。
constexpr float kHeadingMinimum = 1.0e-4f;

class TextSink final : public HIKARI::IProjectDataTextSink {
public:
    void Receive(const HIKARI::ProjectDataReadResult& result, std::string_view utf8Text) override {
        ok = result.Succeeded();
        text.assign(utf8Text.data(), utf8Text.size());
    }
    bool ok = false;
    std::string text;
};

// 1 行の count 個の数（コンマ区切り）。数でない行（見出し）・足りない行は false。
bool ParseRow(std::string_view line, float* values, size_t count) {
    const std::string row(line);
    const char* cursor = row.c_str();
    for (size_t i = 0; i < count; ++i) {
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

Quat NormalizeQuat(Quat q) {
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return length > 1e-6f ? Quat{q.x / length, q.y / length, q.z / length, q.w / length} : Quat{0.0f, 0.0f, 0.0f, 1.0f};
}

void Parse(const std::string& text, OpeningState& state) {
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        const std::string_view line(text.data() + start, end - start);
        start = end + 1;
        float v[kTrackColumns]{};
        if (!ParseRow(line, v, kTrackColumns))
            continue;
        // 時刻は増えて行く行だけを使う。
        if (!state.rows.empty() && v[0] <= state.rows.back().t)
            continue;
        OpeningTrackRow row;
        row.t = v[0];
        row.player = {v[1], v[2], v[3]};
        row.rotation = NormalizeQuat({v[4], v[5], v[6], v[7]});
        state.rows.push_back(row);
    }
}

} // namespace

bool Load(HIKARI::WorldView& world, Opening& opening) {
    OpeningState& state = opening.state;
    state.rows.clear();
    TextSink sink;
    if (!opening.tracksFile.empty())
        world.GetProjectData().ReadText(opening.tracksFile, sink);
    if (sink.ok)
        Parse(sink.text, state);
    if (state.rows.size() < 2) {
        GameLog::WarnBounded<256>("Flow", "[Opening] 動きの表が読めません（Data/%s）。開幕の演出をしません",
                                  opening.tracksFile.c_str());
        state.rows.clear();
        return false;
    }
    GameLog::InfoBounded<256>("Flow", "OpeningTable rows=%zu seconds=%.3f file=%s", state.rows.size(),
                              static_cast<double>(state.rows.back().t), opening.tracksFile.c_str());
    return true;
}

float EndSeconds(const OpeningState& state) { return state.rows.empty() ? 0.0f : state.rows.back().t; }

OpeningTrackRow RowAt(const OpeningState& state, float seconds) {
    const std::vector<OpeningTrackRow>& rows = state.rows;
    if (rows.empty())
        return {};
    if (rows.size() < 2 || seconds <= rows.front().t)
        return rows.front();
    if (seconds >= rows.back().t)
        return rows.back();
    const auto next = std::upper_bound(rows.begin(), rows.end(), seconds,
                                       [](float t, const OpeningTrackRow& row) { return t < row.t; });
    const OpeningTrackRow& b = *next;
    const OpeningTrackRow& a = *(next - 1);
    const float share = (seconds - a.t) / std::max(b.t - a.t, 1e-6f);
    OpeningTrackRow row;
    row.t = seconds;
    row.player = VectorMath::Lerp(a.player, b.player, share);
    row.rotation = VectorMath::Nlerp(a.rotation, b.rotation, share);
    return row;
}

Vec3 ToWorld(const OpeningState& state, Vec3 local) {
    return VectorMath::Add(state.stageOrigin, VectorMath::RotateY(local, state.stageYaw));
}

Quat RotationToWorld(const OpeningState& state, Quat local) {
    return NormalizeQuat(VectorMath::Multiply(BossMath::YawRotation(state.stageYaw), local));
}

HIKARI::GameProjectTransform PlayerAt(const OpeningState& state, float seconds) {
    const OpeningTrackRow row = RowAt(state, seconds);
    HIKARI::GameProjectTransform pose{};
    pose.position = ToWorld(state, row.player);
    pose.rotation = RotationToWorld(state, row.rotation);
    pose.scale = {1.0f, 1.0f, 1.0f};
    return pose;
}

Vec3 PlayerHeading(const OpeningState& state, float seconds) {
    const Vec3 now = ToWorld(state, RowAt(state, seconds).player);
    const Vec3 next = ToWorld(state, RowAt(state, seconds + kHeadingSpan).player);
    const Vec3 step = VectorMath::Difference(next, now);
    if (VectorMath::Length(step) < kHeadingMinimum)
        return {};
    return VectorMath::Normalize(step, Vec3{});
}

} // namespace Project_TD2_2::OpeningTable
