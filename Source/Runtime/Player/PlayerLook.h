#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/VfxTypes.h"

namespace Project_TD2_2 {

// プレイヤーの見た目（c-e33c59）：長衣の模型（Assets/Models/Player/PlayerRobe.gltf。骨は下半身なし）を、プレイヤーの子の
// 物体に置き、速さと状態でクリップを流し（待機・移動・速い移動・回避）、加速と旋回で上体を傾け、裾と袖をばねで遅らせる。
// 規則（当たり・動き）には触れない。プレイヤーの物体に付ける。
struct PlayerLookSpring {
    float angle = 0.0f;    // 度
    float velocity = 0.0f; // 度/秒
};

struct PlayerLook : HIKARI::Component {
    HIKARI_COMPONENT(PlayerLook, "プレイヤーの見た目（骨と動き）")

    FIELD(bool, enabled, true, "有効", HIKARI::Group("模型とクリップ"))
    FIELD(HIKARI::Entity, bodyObject, {}, "見た目の模型の物体（模型と動画の部品。プレイヤーの子）")
    FIELD(std::string, idleClip, "Idle", "待機のクリップ（浮いて息をする）")
    FIELD(std::string, moveClip, "Move", "移動のクリップ")
    FIELD(std::string, runClip, "Run", "速い移動のクリップ")
    FIELD(std::string, dodgeClip, "Dodge", "回避（ローリング）のクリップ")
    FIELD(float, blendSeconds, 0.28f, "クリップを替える時に混ぜる長さ (秒)", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, dodgeBlendSeconds, 0.06f, "回避に入る時に混ぜる長さ (秒)", HIKARI::Range(0.0f, 1.0f))

    FIELD(float, moveStartSpeed, 0.6f, "移動のクリップに入る速さ (m/s)", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Group("速さで替える"))
    FIELD(float, moveStopSpeed, 0.3f, "待機へ戻る速さ (m/s。入る速さより小さく)", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, runStartSpeed, 4.6f, "速い移動に入る速さ (m/s)", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, runStopSpeed, 4.25f, "移動へ戻る速さ (m/s)", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, moveClipSpeed, 3.8f, "移動のクリップが 1 倍で合う速さ (m/s)", HIKARI::Range(0.1f, 50.0f))
    FIELD(float, runClipSpeed, 5.2f, "速い移動のクリップが 1 倍で合う速さ (m/s)", HIKARI::Range(0.1f, 50.0f))
    FIELD(float, playRateMin, 0.65f, "クリップの速さの下限（倍）", HIKARI::Range(0.05f, 4.0f))
    FIELD(float, playRateMax, 1.5f, "クリップの速さの上限（倍）", HIKARI::Range(0.05f, 4.0f))
    FIELD(float, speedSmoothSeconds, 0.08f, "速さをならす長さ (秒)", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, accelSmoothSeconds, 0.12f, "加速をならす長さ (秒)", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, teleportDistance, 3.0f, "1 フレームでこれより動いたら瞬間移動として、ばねを戻す (m)",
          HIKARI::Range(0.1f, 100.0f))

    FIELD(float, leanPerAccel, 1.6f, "前後の加速で上体を傾ける量 (度 / (m/s²))", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Group("上体の傾き"))
    FIELD(float, leanMax, 14.0f, "前後の傾きの上限 (度)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, bankPerAccel, 1.4f, "横の加速（旋回を含む）で内へ傾ける量 (度 / (m/s²))", HIKARI::Range(0.0f, 20.0f))
    FIELD(float, bankMax, 14.0f, "左右の傾きの上限 (度)", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, leanFrequency, 3.2f, "上体のばねの速さ (Hz)", HIKARI::Range(0.1f, 20.0f))
    FIELD(float, leanDamping, 0.75f, "上体のばねの減衰（1 で揺れ戻らない）", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, chestShare, 0.4f, "傾きのうち胸が受け持つ割合（残りは背）", HIKARI::Range(0.0f, 1.0f))

    FIELD(float, skirtGain, 2.4f, "加速で裾が振れる量 (度 / (m/s²))", HIKARI::Range(0.0f, 30.0f),
          HIKARI::Group("裾と袖のなびき"))
    FIELD(float, skirtMax, 28.0f, "裾の振れの上限 (度)", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, skirtFrequency, 1.9f, "裾のばねの速さ (Hz。小さいほどゆっくり揺れ戻る)", HIKARI::Range(0.1f, 20.0f))
    FIELD(float, skirtDamping, 0.45f, "裾のばねの減衰", HIKARI::Range(0.05f, 2.0f))
    FIELD(float, skirtTipShare, 0.6f, "裾の下の節に足す振れ（上の節の振れに対する倍率。上の節の分は受け継ぐ）",
          HIKARI::Range(0.0f, 3.0f))
    FIELD(float, sleeveGain, 2.0f, "加速で袖が振れる量 (度 / (m/s²))", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, sleeveMax, 32.0f, "袖の振れの上限 (度)", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, sleeveFrequency, 2.3f, "袖のばねの速さ (Hz)", HIKARI::Range(0.1f, 20.0f))
    FIELD(float, sleeveDamping, 0.45f, "袖のばねの減衰", HIKARI::Range(0.05f, 2.0f))

    // 霧の体（c-a41ba9）：足もとに付く流体の域（資産の源＝衣の中の芯・襟の筋・裾から流れ落ちる尾）と、骨に付いて動く注入
    // （笠と猿面の間の霧の頭・袖口から出る霧の手）。注入の濃さは「中心に 1 秒で足す濃さ」。
    FIELD(HIKARI::VfxAsset, mistEffect, (HIKARI::VfxAsset{"b7e14c2a9d3f4a8e9c51d06a2f7b3e48"}),
          "霧の体のエフェクト（足もとに付く流体の域。空なら霧を出さない）", HIKARI::Group("霧の体"))
    FIELD(float, mistAmount, 0.45f, "資産の源（芯・襟・裾・尾）の量（倍率）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, mistRollPuff, 2.2f, "ローリングの間の量（倍率）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, mistRideScale, 0.5f, "筋斗雲の上の量（倍率）", HIKARI::Range(0.0f, 2.0f))
    FIELD(float, mistHeadStrength, 260.0f, "霧の頭：注入の濃さ（0 で出さない）", HIKARI::Range(0.0f, 10000.0f))
    FIELD(float, mistHeadRadius, 0.13f, "霧の頭：半径 (m)", HIKARI::Range(0.01f, 1.0f))
    FIELD(HIKARI::Vec3, mistHeadOffset, (HIKARI::Vec3{0.0f, 0.13f, 0.0f}),
          "霧の頭：頭の骨の根からの位置（体の向きで 左・上・前 m）")
    FIELD(float, mistHeadRise, 0.05f, "霧の頭：昇る速さ (m/s)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, mistHeadHeat, 0.6f, "霧の頭：温度（高いほど光って昇る）", HIKARI::Range(0.0f, 10.0f))
    FIELD(float, mistHandStrength, 110.0f, "霧の手：注入の濃さ（0 で出さない）", HIKARI::Range(0.0f, 10000.0f))
    FIELD(float, mistHandRadius, 0.06f, "霧の手：半径 (m)", HIKARI::Range(0.01f, 1.0f))
    FIELD(float, mistHandReach, 0.19f, "霧の手：手首の骨の根から、袖口の先へ出す長さ (m)", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, mistHandSpeed, 0.15f, "霧の手：袖口から出る速さ (m/s)", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, mistHandDrop, 0.12f, "霧の手：下へ垂れる速さ (m/s)", HIKARI::Range(0.0f, 5.0f))

    FIELD(int, traceEveryFrames, 0, "記録の間隔（フレーム。0 で出さない。確かめ用）", HIKARI::Range(0, 600),
          HIKARI::Group("確かめ"))

    // 実行時（保存しない）。
    bool started = false;
    std::string playing;
    float playRate = 1.0f;
    int band = 0; // 0 待機・1 移動・2 速い移動
    bool dodging = false;
    bool hasLast = false;
    HIKARI::GameProjectFloat3 lastPosition{};
    HIKARI::GameProjectFloat3 velocity{};
    HIKARI::GameProjectFloat3 lastVelocity{};
    HIKARI::GameProjectFloat3 accel{};
    float lastYaw = 0.0f;
    float yawRate = 0.0f;
    PlayerLookSpring lean{}, bank{};
    PlayerLookSpring skirtPitch{}, skirtRoll{};
    PlayerLookSpring sleevePitch{}, sleeveRoll{};
    int traceCounter = 0;
    std::string failedClip;
    HIKARI::GameProjectVfxPlaybackHandle mistVfx{};
    bool mistAccepted = true;
};

namespace PlayerLookSystem {
// 描画のフレームごと（姿の補間の後、骨の動画の評価の前）。
void LateUpdate(HIKARI::WorldView& world, float dt);
} // namespace PlayerLookSystem

} // namespace Project_TD2_2
