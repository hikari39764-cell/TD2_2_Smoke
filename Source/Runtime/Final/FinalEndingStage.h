#pragma once

#include "HIKARI/Project/WorldView.h"
#include "FinalEndingComponent.h"

// 第 3 段階の締めの演出の舞台と表：表を読み、始めた時の向きの回し分で舞台の道筋を積み上げ、ある時刻の舞台・プレイヤー・
// 大蛇の頭・ひょうたんの姿を出す。道筋は始めた時に全部積み上げておくので、時刻から決まった姿が出る（跳んでも同じ）。
// 世界（物理・入力・見た目）には触れない。
namespace Project_TD2_2::FinalEndingStage {

// 表を読む（1 度だけ。読めなければ警告を書いて false）。
bool LoadTables(HIKARI::WorldView& world, FinalEnding& ending);
// 舞台の道筋を積み上げる：origin は舞台の原点、startYaw は始めの向き、turn は決めた向きまでの回し分（ラジアン）。
void Build(FinalEndingState& state, HIKARI::GameProjectFloat3 origin, float startYaw, float turn, float startSpeed,
           float speedBlendSeconds);
// 表の最後の時刻（秒）。
float EndSeconds(const FinalEndingState& state);

// 時刻 seconds の舞台。
FinalEndingStagePose StageAt(const FinalEndingState& state, float seconds);
// 舞台の空間の点・向き・回転を世界へ。
HIKARI::GameProjectFloat3 ToWorld(const FinalEndingStagePose& stage, HIKARI::GameProjectFloat3 local);
HIKARI::GameProjectQuaternion RotationToWorld(const FinalEndingStagePose& stage, HIKARI::GameProjectQuaternion local);
// 時刻 seconds の表の行（前後の行の間は混ぜる。置き方は前の行の物）。
FinalEndingTrackRow RowAt(const FinalEndingState& state, float seconds);

// 時刻 seconds のプレイヤーの姿（世界）：体の中心、向き（ラジアン）、傾き（ラジアン。左が下がる向きが正）、加速の
// 見た目、縦の傾き（ラジアン。頭を上げる向きが正）。始めから blendSeconds の間は、始めた時の動きの続きから表の姿へ混ぜる。
struct PlayerPose {
    HIKARI::GameProjectFloat3 center{};
    float yaw = 0.0f;
    float bank = 0.0f;
    float boost = 0.0f;
    float pitch = 0.0f;
};
PlayerPose PlayerAt(const FinalEndingState& state, float seconds, float blendSeconds);
// プレイヤーの体の向きの回転（向きの後に、縦の傾き、前の軸回りの傾き）。
HIKARI::GameProjectQuaternion PlayerRotation(const PlayerPose& pose);
// 時刻 seconds の大蛇の頭（世界。始めから blendSeconds の間は、始めた時の動きの続きから表の位置へ混ぜる）。
HIKARI::GameProjectFloat3 HeadAt(const FinalEndingState& state, float seconds, float blendSeconds);

// 時刻 seconds のひょうたん（世界）：中心、向き（口が +Y）、大きさの倍率、置き方。
struct GourdPose {
    HIKARI::GameProjectFloat3 center{};
    HIKARI::GameProjectQuaternion rotation{0.0f, 0.0f, 0.0f, 1.0f};
    float scale = 1.0f;
    FinalEndingGourdMode mode = FinalEndingGourdMode::Back;
};
GourdPose GourdAt(const FinalEndingState& state, float seconds);

} // namespace Project_TD2_2::FinalEndingStage
