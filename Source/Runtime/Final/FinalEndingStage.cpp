#include "FinalEndingStage.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

#include "HIKARI/Project/ProjectDataView.h"
#include "../Boss/BossMath.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2::FinalEndingStage {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using Quat = HIKARI::GameProjectQuaternion;

// 表の列の数（時刻を含む）。
constexpr size_t kTrackColumns = 22;
constexpr size_t kBoltColumns = 9;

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

template <class Callback>
void ForEachLine(const std::string& text, Callback&& callback) {
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        callback(std::string_view(text.data() + start, end - start));
        start = end + 1;
    }
}

bool ReadText(HIKARI::WorldView& world, const std::string& file, std::string& out) {
    TextSink sink;
    if (!file.empty())
        world.GetProjectData().ReadText(file, sink);
    out = std::move(sink.text);
    return sink.ok;
}

FinalEndingGourdMode ModeOf(float value) {
    const int mode = static_cast<int>(std::lround(value));
    return mode >= 0 && mode <= static_cast<int>(FinalEndingGourdMode::Drink) ? static_cast<FinalEndingGourdMode>(mode)
                                                                              : FinalEndingGourdMode::Back;
}

Quat NormalizeQuat(Quat q) {
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return length > 1e-6f ? Quat{q.x / length, q.y / length, q.z / length, q.w / length} : Quat{0.0f, 0.0f, 0.0f, 1.0f};
}

void ParseTracks(const std::string& text, FinalEndingState& state) {
    ForEachLine(text, [&](std::string_view line) {
        float v[kTrackColumns]{};
        if (!ParseRow(line, v, kTrackColumns))
            return;
        // 時刻は増えて行く行だけを使う。
        if (!state.rows.empty() && v[0] <= state.rows.back().t)
            return;
        FinalEndingTrackRow row;
        row.t = v[0];
        row.stageSpeed = v[1];
        row.stageTurn = v[2];
        row.stageY = v[3];
        row.player = {v[4], v[5], v[6]};
        row.playerYaw = v[7];
        row.playerBank = v[8];
        row.playerBoost = v[9];
        row.head = {v[10], v[11], v[12]};
        row.gourd = {v[13], v[14], v[15]};
        row.gourdRotation = NormalizeQuat({v[16], v[17], v[18], v[19]});
        row.gourdScale = std::max(v[20], 0.01f);
        row.gourdMode = ModeOf(v[21]);
        state.rows.push_back(row);
    });
}

void ParseBolts(const std::string& text, FinalEndingState& state) {
    ForEachLine(text, [&](std::string_view line) {
        float v[kBoltColumns]{};
        if (!ParseRow(line, v, kBoltColumns))
            return;
        FinalEndingBolt bolt;
        bolt.strike = v[0];
        bolt.charge = std::max(v[1], 0.0f);
        bolt.origin = {v[2], v[3], v[4]};
        bolt.target = {v[5], v[6], v[7]};
        bolt.radius = std::max(v[8], 0.0f);
        state.bolts.push_back(bolt);
    });
    std::sort(state.bolts.begin(), state.bolts.end(),
              [](const FinalEndingBolt& a, const FinalEndingBolt& b) { return a.strike < b.strike; });
}

// 時刻 seconds の前の行の番号と、次の行までの割合（表の外は端の行のまま）。
size_t Locate(const FinalEndingState& state, float seconds, float& share) {
    const std::vector<FinalEndingTrackRow>& rows = state.rows;
    share = 0.0f;
    if (rows.size() < 2 || seconds <= rows.front().t)
        return 0;
    if (seconds >= rows.back().t)
        return rows.size() - 1;
    const auto next = std::upper_bound(rows.begin(), rows.end(), seconds,
                                       [](float t, const FinalEndingTrackRow& row) { return t < row.t; });
    const size_t b = static_cast<size_t>(next - rows.begin());
    const size_t a = b - 1;
    share = (seconds - rows[a].t) / std::max(rows[b].t - rows[a].t, 1e-6f);
    return a;
}

float BlendShare(float seconds, float blendSeconds) {
    return blendSeconds > 0.0f ? VectorMath::Smoothstep(VectorMath::Clamp01(seconds / blendSeconds)) : 1.0f;
}

} // namespace

bool LoadTables(HIKARI::WorldView& world, FinalEnding& ending) {
    FinalEndingState& state = ending.state;
    if (state.tablesTried)
        return state.tablesLoaded;
    state.tablesTried = true;
    state.rows.clear();
    state.bolts.clear();
    std::string text;
    if (ReadText(world, ending.endingTracksFile, text))
        ParseTracks(text, state);
    if (state.rows.size() < 2) {
        GameLog::WarnBounded<256>("Boss", "[FinalEnding] 動きの表が読めません（Data/%s）。締めの演出をしません",
                                  ending.endingTracksFile.c_str());
        state.rows.clear();
        return false;
    }
    // 雷の表は無くてもよい（雷を出さないだけ）。
    if (!ending.endingBoltsFile.empty()) {
        if (ReadText(world, ending.endingBoltsFile, text))
            ParseBolts(text, state);
        else
            GameLog::WarnBounded<256>("Boss", "[FinalEnding] 雷の表が読めません（Data/%s）。雷を出しません",
                                      ending.endingBoltsFile.c_str());
    }
    state.tablesLoaded = true;
    GameLog::InfoBounded<256>("Boss", "EndingTables rows=%zu seconds=%.3f bolts=%zu file=%s", state.rows.size(),
                              static_cast<double>(state.rows.back().t), state.bolts.size(),
                              ending.endingTracksFile.c_str());
    return true;
}

void Build(FinalEndingState& state, Vec3 origin, float startYaw, float turn, float startSpeed,
           float speedBlendSeconds) {
    state.stageOrigin = origin;
    state.stageStartYaw = startYaw;
    state.stageTurn = turn;
    const size_t n = state.rows.size();
    state.stagePath.assign(n, Vec3{});
    state.stageYaw.assign(n, startYaw);
    for (size_t i = 0; i < n; ++i)
        state.stageYaw[i] = startYaw + turn * state.rows[i].stageTurn;
    // 始めの速さ：始めた時のプレイヤーの速さ（舞台の前の向きの成分）から入り、表の速さへなじませる。
    // 表の速さでいきなり走り出すと、舞台に付いたカメラから見て、プレイヤーが手前へ滑ってから戻る。
    const float gap = n > 0 ? startSpeed - state.rows[0].stageSpeed : 0.0f;
    const auto speedAt = [&](size_t i) {
        return state.rows[i].stageSpeed + gap * (1.0f - BlendShare(state.rows[i].t, speedBlendSeconds));
    };
    // 前の向きに、行の間の速さと向きの平均で進める（台形）。
    for (size_t i = 1; i < n; ++i) {
        const FinalEndingTrackRow& a = state.rows[i - 1];
        const FinalEndingTrackRow& b = state.rows[i];
        const Vec3 va = VectorMath::Scale(BossMath::Forward(state.stageYaw[i - 1]), speedAt(i - 1));
        const Vec3 vb = VectorMath::Scale(BossMath::Forward(state.stageYaw[i]), speedAt(i));
        state.stagePath[i] =
            VectorMath::Add(state.stagePath[i - 1], VectorMath::Scale(VectorMath::Add(va, vb), 0.5f * (b.t - a.t)));
    }
}

float EndSeconds(const FinalEndingState& state) { return state.rows.empty() ? 0.0f : state.rows.back().t; }

FinalEndingStagePose StageAt(const FinalEndingState& state, float seconds) {
    FinalEndingStagePose pose;
    pose.origin = state.stageOrigin;
    pose.yaw = state.stageStartYaw;
    if (state.rows.empty() || state.stagePath.size() != state.rows.size())
        return pose;
    float share = 0.0f;
    const size_t a = Locate(state, seconds, share);
    const size_t b = std::min(a + 1, state.rows.size() - 1);
    const Vec3 path = VectorMath::Lerp(state.stagePath[a], state.stagePath[b], share);
    const float y = VectorMath::Lerp(state.rows[a].stageY, state.rows[b].stageY, share);
    pose.origin = VectorMath::Add(state.stageOrigin, VectorMath::Add(path, Vec3{0.0f, y, 0.0f}));
    pose.yaw = VectorMath::Lerp(state.stageYaw[a], state.stageYaw[b], share);
    return pose;
}

Vec3 ToWorld(const FinalEndingStagePose& stage, Vec3 local) {
    return VectorMath::Add(stage.origin, VectorMath::RotateY(local, stage.yaw));
}

Quat RotationToWorld(const FinalEndingStagePose& stage, Quat local) {
    return NormalizeQuat(VectorMath::Multiply(BossMath::YawRotation(stage.yaw), local));
}

FinalEndingTrackRow RowAt(const FinalEndingState& state, float seconds) {
    if (state.rows.empty())
        return {};
    float share = 0.0f;
    const size_t a = Locate(state, seconds, share);
    const size_t b = std::min(a + 1, state.rows.size() - 1);
    const FinalEndingTrackRow& ra = state.rows[a];
    const FinalEndingTrackRow& rb = state.rows[b];
    FinalEndingTrackRow row = ra;
    const auto mix = [&](float x, float y) { return VectorMath::Lerp(x, y, share); };
    row.t = seconds;
    row.stageSpeed = mix(ra.stageSpeed, rb.stageSpeed);
    row.stageTurn = mix(ra.stageTurn, rb.stageTurn);
    row.stageY = mix(ra.stageY, rb.stageY);
    row.player = VectorMath::Lerp(ra.player, rb.player, share);
    row.playerYaw = mix(ra.playerYaw, rb.playerYaw);
    row.playerBank = mix(ra.playerBank, rb.playerBank);
    row.playerBoost = mix(ra.playerBoost, rb.playerBoost);
    row.head = VectorMath::Lerp(ra.head, rb.head, share);
    row.gourd = VectorMath::Lerp(ra.gourd, rb.gourd, share);
    row.gourdRotation = VectorMath::Nlerp(ra.gourdRotation, rb.gourdRotation, share);
    row.gourdScale = mix(ra.gourdScale, rb.gourdScale);
    return row;
}

PlayerPose PlayerAt(const FinalEndingState& state, float seconds, float blendSeconds) {
    const FinalEndingStagePose stage = StageAt(state, seconds);
    const FinalEndingTrackRow row = RowAt(state, seconds);
    const float u = BlendShare(seconds, blendSeconds);
    const Vec3 carried =
        VectorMath::Add(state.startPlayer, VectorMath::Scale(state.startPlayerVelocity, std::max(seconds, 0.0f)));
    const float tableYaw = stage.yaw + row.playerYaw * VectorMath::kRadiansPerDegree;
    PlayerPose pose;
    pose.center = VectorMath::Lerp(carried, ToWorld(stage, row.player), u);
    pose.yaw = state.startPlayerYaw + BossMath::WrapPi(tableYaw - state.startPlayerYaw) * u;
    pose.bank = row.playerBank * VectorMath::kRadiansPerDegree * u;
    pose.boost = row.playerBoost;
    return pose;
}

Quat PlayerRotation(const PlayerPose& pose) {
    // 前の軸（+Z）回りに、左（+X）が下がる向きへ傾ける。
    const float half = -pose.bank * 0.5f;
    const Quat bank{0.0f, 0.0f, std::sin(half), std::cos(half)};
    return NormalizeQuat(VectorMath::Multiply(BossMath::YawRotation(pose.yaw), bank));
}

Vec3 HeadAt(const FinalEndingState& state, float seconds, float blendSeconds) {
    const FinalEndingStagePose stage = StageAt(state, seconds);
    const FinalEndingTrackRow row = RowAt(state, seconds);
    const Vec3 carried =
        VectorMath::Add(state.startHead, VectorMath::Scale(state.startHeadVelocity, std::max(seconds, 0.0f)));
    return VectorMath::Lerp(carried, ToWorld(stage, row.head), BlendShare(seconds, blendSeconds));
}

GourdPose GourdAt(const FinalEndingState& state, float seconds) {
    const FinalEndingStagePose stage = StageAt(state, seconds);
    const FinalEndingTrackRow row = RowAt(state, seconds);
    GourdPose pose;
    pose.center = ToWorld(stage, row.gourd);
    pose.rotation = RotationToWorld(stage, row.gourdRotation);
    pose.scale = row.gourdScale;
    pose.mode = row.gourdMode;
    return pose;
}

} // namespace Project_TD2_2::FinalEndingStage
