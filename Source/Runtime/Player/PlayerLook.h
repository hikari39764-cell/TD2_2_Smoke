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

// 検査器の並び（c-d7e123）：よく触るのは「全体」の倍率（1 が既定の見た目）だけで、最初に開いているのもこの組だけ。
// 細かい値は意味ごとの組（最初は閉じる）、ふつう触らない値は「内部」。場面に保存されているのは bodyObject と mistEffect
// だけ（ほかは既定値で動く）なので、項目の名前を変えても場面は壊れない。
struct PlayerLook : HIKARI::Component {
    HIKARI_COMPONENT(PlayerLook, "プレイヤーの見た目（骨と動き・霧の体）")

    // ---- 全体（よく触る倍率）
    FIELD(bool, enabled, true, "有効", HIKARI::Group("全体"))
    NOTE("よく触るのはこの組の倍率（1 がいまの見た目）。細かい値は下の閉じた組。霧の色はエフェクト PlayerBodyMist の"
         "層 Mist Domain（流体の域の Look）で変える。")
    FIELD(float, motionSpeed, 1.0f, "動きの速さ（倍）", HIKARI::Range(0.25f, 3.0f), HIKARI::Step(0.01f),
          HIKARI::Tip(
              "待機・移動・速い移動のクリップの再生の速さに掛ける。回避はローリングの長さに合わせるので変わらない。"))
    FIELD(float, swayStrength, 1.0f, "揺れの強さ（倍）", HIKARI::Range(0.0f, 3.0f), HIKARI::Step(0.01f),
          HIKARI::Tip("加速と旋回で上体が傾く量と、裾・袖がなびく量に掛ける。0 で傾かず、なびかない。"))
    FIELD(float, swaySpeed, 1.0f, "揺れの速さ（倍）", HIKARI::Range(0.25f, 3.0f), HIKARI::Step(0.01f),
          HIKARI::Tip("上体・裾・袖のばねの速さに掛ける。下げるとゆっくり重く揺れ戻り、上げると軽く素早く戻る。"))
    FIELD(float, mistAmount, 1.0f, "霧の量（倍）", HIKARI::Range(0.0f, 4.0f), HIKARI::Step(0.01f),
          HIKARI::Tip("霧の体（衣の中・襟・裾）と霧の頭・霧の手の、全部の量に掛ける。0 で霧を出さない。"))
    FIELD(float, mistGlow, 1.0f, "霧の光（倍）", HIKARI::Range(0.0f, 4.0f), HIKARI::Step(0.01f),
          HIKARI::Tip("霧の熱に掛ける。熱のある所（襟の筋・霧の頭・霧の手）が光る強さ。熱は昇る力にもなるので、"
                      "上げると霧が少し昇りやすい。0 で光らない。"))

    // ---- 動き（クリップを替える速さと、再生の速さ）
    FIELD(float, blendSeconds, 0.28f, "切り替えの混ぜ（秒）", HIKARI::Range(0.0f, 2.0f), HIKARI::Group("動き", false),
          HIKARI::Tip("待機・移動・速い移動のクリップを替える時に混ぜる長さ。"))
    FIELD(float, dodgeBlendSeconds, 0.06f, "回避に入る混ぜ（秒）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, moveStartSpeed, 0.6f, "歩き出す速さ（m/s）", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Tip("これより速く動くと移動のクリップへ替える。"))
    FIELD(float, runStartSpeed, 4.6f, "速い移動に入る速さ（m/s）", HIKARI::Range(0.0f, 50.0f))
    FIELD(float, switchMargin, 0.3f, "戻る時の差（m/s）", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Tip("入る速さよりこれだけ遅くなってから、一つ前のクリップへ戻す（境目で行き来しない）。"))
    FIELD(float, moveClipSpeed, 3.8f, "移動のクリップの 1 倍の速さ（m/s）", HIKARI::Range(0.1f, 50.0f),
          HIKARI::Tip("この速さで動く時に、移動のクリップを 1 倍で流す（速さに比例して再生を速める）。"))
    FIELD(float, runClipSpeed, 5.2f, "速い移動のクリップの 1 倍の速さ（m/s）", HIKARI::Range(0.1f, 50.0f))

    // ---- 上体の傾き（加速と旋回で傾くばね）
    FIELD(float, leanPerAccel, 1.6f, "前後の傾き（度 / m/s²）", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Group("上体の傾き", false), HIKARI::Tip("前後の加速 1 m/s² あたりに傾ける角度。"))
    FIELD(float, bankPerAccel, 1.4f, "左右の傾き（度 / m/s²）", HIKARI::Range(0.0f, 20.0f),
          HIKARI::Tip("横の加速（旋回を含む）1 m/s² あたりに内側へ傾ける角度。"))
    FIELD(float, tiltMax, 14.0f, "傾きの上限（度）", HIKARI::Range(0.0f, 60.0f))
    FIELD(float, leanFrequency, 3.2f, "戻る速さ（Hz）", HIKARI::Range(0.1f, 20.0f),
          HIKARI::Tip("ばねの速さ。小さいほどゆっくり戻る（全体の「揺れの速さ」が掛かる）。"))
    FIELD(float, leanDamping, 0.75f, "収まり（1 で揺れ返さない）", HIKARI::Range(0.05f, 2.0f))

    // ---- 裾と袖のなびき（加速で遅れて揺れるばね）
    FIELD(float, skirtGain, 2.4f, "裾の振れ（度 / m/s²）", HIKARI::Range(0.0f, 30.0f), HIKARI::Group("裾と袖", false))
    FIELD(float, skirtMax, 28.0f, "裾の上限（度）", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, skirtFrequency, 1.9f, "裾の戻る速さ（Hz）", HIKARI::Range(0.1f, 20.0f))
    FIELD(float, sleeveGain, 2.0f, "袖の振れ（度 / m/s²）", HIKARI::Range(0.0f, 30.0f))
    FIELD(float, sleeveMax, 32.0f, "袖の上限（度）", HIKARI::Range(0.0f, 90.0f))
    FIELD(float, sleeveFrequency, 2.3f, "袖の戻る速さ（Hz）", HIKARI::Range(0.1f, 20.0f))
    FIELD(float, clothDamping, 0.45f, "収まり（1 で揺れ返さない）", HIKARI::Range(0.05f, 2.0f),
          HIKARI::Tip("裾と袖のばねの減衰。小さいほど長く揺れる。"))

    // ---- 霧（c-a41ba9。部分ごとの量と熱。全体の「霧の量」「霧の光」が掛かる）
    FIELD(float, bodyMist, 0.45f, "体の霧（衣の中・襟・裾）", HIKARI::Range(0.0f, 8.0f), HIKARI::Group("霧", false),
          HIKARI::Tip("エフェクトの源（芯・襟・裾・尾）の量の倍率。"))
    FIELD(float, mistHeadStrength, 260.0f, "頭の濃さ", HIKARI::Range(0.0f, 10000.0f),
          HIKARI::Tip("笠と猿面の間に入れる霧の濃さ（中心に 1 秒で足す濃さ）。0 で出さない。"))
    FIELD(float, mistHeadRadius, 0.13f, "頭の大きさ（m）", HIKARI::Range(0.01f, 1.0f))
    FIELD(float, mistHeadHeat, 0.6f, "頭の熱", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Tip("高いほど光って昇る。0.12 から光り始め、1.2 でいちばん明るい（エフェクトの発光の温度）。"))
    FIELD(float, mistHandStrength, 110.0f, "手の濃さ", HIKARI::Range(0.0f, 10000.0f),
          HIKARI::Tip("袖口から出す霧の手の濃さ。0 で出さない。"))
    FIELD(float, mistHandRadius, 0.06f, "手の大きさ（m）", HIKARI::Range(0.01f, 1.0f))
    FIELD(float, mistHandHeat, 0.35f, "手の熱", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Tip("高いほど光って昇る（手の霧は下へ垂らしているので、上げすぎると昇ってしまう）。"))
    FIELD(float, mistRollPuff, 2.2f, "回避の間の量（倍）", HIKARI::Range(0.0f, 8.0f))
    FIELD(float, mistRideScale, 0.5f, "筋斗雲の上の量（倍）", HIKARI::Range(0.0f, 2.0f))

    // ---- 設定（模型・クリップ・エフェクトのつなぎ。ふつうは変えない）
    FIELD(HIKARI::Entity, bodyObject, {}, "見た目の模型の物体", HIKARI::Group("設定", false),
          HIKARI::Tip("模型と動画の部品を持つ、プレイヤーの子の物体。"))
    FIELD(std::string, idleClip, "Idle", "待機のクリップ")
    FIELD(std::string, moveClip, "Move", "移動のクリップ")
    FIELD(std::string, runClip, "Run", "速い移動のクリップ")
    FIELD(std::string, dodgeClip, "Dodge", "回避のクリップ")
    FIELD(HIKARI::VfxAsset, mistEffect, (HIKARI::VfxAsset{"b7e14c2a9d3f4a8e9c51d06a2f7b3e48"}), "霧の体のエフェクト",
          HIKARI::Tip("足もとに付く流体の域（PlayerBodyMist）。空なら霧を出さない。"))

    // ---- 内部（ふつうは触らない）
    FIELD(float, playRateMin, 0.65f, "再生の速さの下限（倍）", HIKARI::Range(0.05f, 4.0f),
          HIKARI::Group("内部（ふつうは触らない）", false))
    FIELD(float, playRateMax, 1.5f, "再生の速さの上限（倍）", HIKARI::Range(0.05f, 4.0f))
    FIELD(float, speedSmoothSeconds, 0.08f, "速さをならす長さ（秒）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, accelSmoothSeconds, 0.12f, "加速をならす長さ（秒）", HIKARI::Range(0.0f, 1.0f))
    FIELD(float, teleportDistance, 3.0f, "瞬間移動とみなす距離（m）", HIKARI::Range(0.1f, 100.0f),
          HIKARI::Tip("1 フレームでこれより動いたら、ばねと速さを戻す。"))
    FIELD(float, chestShare, 0.4f, "傾きの胸の割合", HIKARI::Range(0.0f, 1.0f), HIKARI::Tip("残りは背が受け持つ。"))
    FIELD(float, skirtTipShare, 0.6f, "裾の下の節の振れ（倍）", HIKARI::Range(0.0f, 3.0f),
          HIKARI::Tip("上の節の振れに対して、下の節に足す振れの倍率（上の節の分は受け継ぐ）。"))
    FIELD(HIKARI::Vec3, mistHeadOffset, (HIKARI::Vec3{0.0f, 0.13f, 0.0f}), "霧の頭の位置（m）",
          HIKARI::Tip("頭の骨の根から、体の向きで 左・上・前。"))
    FIELD(float, mistHeadRise, 0.05f, "霧の頭の昇る速さ（m/s）", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, mistHandReach, 0.19f, "霧の手の出る位置（m）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Tip("手首の骨の根から、袖口の先へ出す長さ。"))
    FIELD(float, mistHandSpeed, 0.15f, "霧の手の出る速さ（m/s）", HIKARI::Range(0.0f, 5.0f))
    FIELD(float, mistHandDrop, 0.12f, "霧の手の垂れる速さ（m/s）", HIKARI::Range(0.0f, 5.0f))
    FIELD(int, traceEveryFrames, 0, "記録の間隔（フレーム）", HIKARI::Range(0, 600),
          HIKARI::Tip(
              "確かめ用。0 で出さない。10 にすると、クリップ・傾き・霧が受け付けられたか（mist=1/0）を記録に出す。"))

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
