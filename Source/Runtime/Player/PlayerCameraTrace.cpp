#include "PlayerCameraInternal.h"

#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "../Common/GameLog.h"

// カメラの確かめ用の記録（Player の cameraTrace を入れた時だけ、毎フレーム 1 行）。
namespace Project_TD2_2::PlayerCameraDetail {

using VectorMath::kRadiansPerDegree;
using VectorMath::Lerp;

// eye・target は前のフレームに解決した姿勢（補正を含む）。後ろの値（距離・画角・傾き・見下ろし・水平に
// 追うならし・角度）は、このフレームの姿勢を作った時の値。modifier は、前のフレームに出した視点から補正（揺れなど）
// で動いた長さ (m)。lockNear・lockAmount・reacquire は、ロックの見せ方の近さ・重み・向き直しの間か。
// lockTarget・marker はロックの対象と、出した印の位置（1920×1080 の画面の画素。出していない時は負）。
// side・shot・move は二人の構図の、プレイヤーの側・線から外す角（度）・移動の前の向き（度）。
// depthLag・rush・rushSpeed は前後の遅れ (m)・突っ込みの引きの量（0〜1）・ボスの近づく速さ (m/s)。
// lookIdle・recenter・aware・reset は、最後の視点の入力からの秒・背中側へ戻す速さ（度/s）・ボスの近さの量
// （0〜1。効き目はロックの重みの分だけ抜く）・ロックの押しで背中側へ戻している間か。
// collide・offsetCut・wall・castUs は、軸から視点までの距離を壁で縮めた長さ (m)・軸のずらしを縮めた長さ (m)・
// このフレームに当たった物（無ければ 0）・当たりを調べるのに掛かった時間 (µs)。distance は縮めた後の距離。
// rendered は前のフレームに実際に描いた視点（エンジンの最後の安全処理＝Gameplay Camera の CameraFollow の当たりの後）。
// eye との差が、エンジンがこちらの姿勢をさらに動かした長さ。
void Trace(HIKARI::WorldView& world, Player& player, Vec3 body, bool locked, Vec3 submittedEye, float distance,
           float fovRadians, float followSeconds, float dt) {
    HIKARI::GameProjectCameraPose pose{};
    if (!world.GetCamera().GetControlPose(pose))
        return;
    HIKARI::GameProjectCameraPose rendered{};
    if (!world.GetCamera().GetRenderedPose(rendered))
        rendered.eye = pose.eye;
    GameLog::InfoBounded<1200>(
        "PlayerCamera",
        "CameraTrace eye=(%.4f,%.4f,%.4f) target=(%.4f,%.4f,%.4f) player=(%.4f,%.4f,%.4f) locked=%d "
        "distance=%.4f fov=%.4f roll=%.4f lookDown=%.4f follow=%.4f pitch=%.4f yaw=%.4f dt=%.5f modifier=%.5f "
        "lockNear=%.3f lockAmount=%.3f reacquire=%d lockTarget=%llu marker=(%.1f,%.1f) side=%.3f shot=%.2f "
        "move=%.3f depthLag=%.4f rush=%.3f rushSpeed=%.2f lookIdle=%.3f recenter=%.3f aware=%.4f reset=%d "
        "collide=%.4f offsetCut=%.4f wall=%llu castUs=%.2f rendered=(%.4f,%.4f,%.4f)",
        static_cast<double>(pose.eye.x), static_cast<double>(pose.eye.y), static_cast<double>(pose.eye.z),
        static_cast<double>(pose.target.x), static_cast<double>(pose.target.y), static_cast<double>(pose.target.z),
        static_cast<double>(body.x), static_cast<double>(body.y), static_cast<double>(body.z), static_cast<int>(locked),
        static_cast<double>(distance), static_cast<double>(fovRadians / kRadiansPerDegree),
        static_cast<double>(player.cameraShape.rollRadians / kRadiansPerDegree),
        static_cast<double>(player.cameraShape.lookDownRadians / kRadiansPerDegree), static_cast<double>(followSeconds),
        static_cast<double>(player.cameraPitchNow / kRadiansPerDegree),
        static_cast<double>(player.cameraYaw / kRadiansPerDegree), static_cast<double>(dt),
        static_cast<double>(std::hypot(pose.eye.x - player.cameraTraceEye.x, pose.eye.y - player.cameraTraceEye.y,
                                       pose.eye.z - player.cameraTraceEye.z)),
        static_cast<double>(player.lockNearness), static_cast<double>(player.lockAmount),
        static_cast<int>(player.lockReacquiring), static_cast<unsigned long long>(player.lockTargetHandle.value),
        static_cast<double>(player.lockMarkerX), static_cast<double>(player.lockMarkerY),
        static_cast<double>(player.lockSide),
        static_cast<double>(Lerp(player.lockShotAngleFar, player.lockShotAngleNear, player.lockNearness)),
        static_cast<double>(std::atan2(player.moveForward.x, player.moveForward.z) / kRadiansPerDegree),
        static_cast<double>(player.cameraDepthLag), static_cast<double>(player.lockRushAmount),
        static_cast<double>(player.lockRushSpeed), static_cast<double>(player.cameraLookIdleSeconds),
        static_cast<double>(player.freeRecenterRate / kRadiansPerDegree), static_cast<double>(player.freeBossAware),
        static_cast<int>(player.cameraResetting), static_cast<double>(player.cameraCollisionCut),
        static_cast<double>(player.cameraCollisionOffsetCut),
        static_cast<unsigned long long>(player.cameraCollisionHit), static_cast<double>(player.cameraCollisionMicros),
        static_cast<double>(rendered.eye.x), static_cast<double>(rendered.eye.y), static_cast<double>(rendered.eye.z));
    player.cameraTraceEye = submittedEye;
}

} // namespace Project_TD2_2::PlayerCameraDetail
