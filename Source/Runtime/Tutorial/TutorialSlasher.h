#pragma once

#include <array>
#include <cstdint>

#include "HIKARI/Game.h"
#include "HIKARI/Project/ValueTypes.h"
#include "HIKARI/Project/VfxView.h"

namespace Project_TD2_2 {

// カカシが飛ばす三日月の斬撃 1 つ。規則（固定 tick）の動きと、見た目（描画のフレーム）の再生をまとめて持つ。
struct TutorialSlash {
    enum class Phase : uint8_t {
        Idle,   // 空き
        Flying, // 飛んでいる（当たる・吸われる）
        Pulled, // 吸い込みに捕まり、口へ引き込まれている
        Fading, // 消えていく（当たった・飛び切った・入りきった）。霧が消えるまで見た目だけ残す
    };
    Phase phase = Phase::Idle;
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 previousPosition{};
    // 飛ぶ向き（長さ 1）と、刃の幅の向き（長さ 1、水平）。
    HIKARI::GameProjectFloat3 direction{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 across{1.0f, 0.0f, 0.0f};
    HIKARI::GameProjectFloat3 velocity{};
    float width = 0.0f;
    float travelled = 0.0f;
    // 回避の無敵で抜けた（もう当たらない）。
    bool dodged = false;
    // 炎の斬撃（炎の刃のエフェクトで出し、吸い取るとヒョウタンが火弾になる）。撃った時に決め、飛んでいる間は変えない。
    bool fire = false;
    // 引き込み：始めの位置・幅と、捕まってからの秒。
    HIKARI::GameProjectFloat3 pullFrom{};
    float pullWidth = 0.0f;
    float pullTime = 0.0f;
    // 見た目の入力：刃の霧の量・光・噛んだ時の膨らみ・砕ける残り秒・細さ・消えるまでの残り秒。
    float fly = 1.0f;
    float glow = 1.0f;
    float bite = 0.0f;
    float impactSeconds = 0.0f;
    float pinch = 1.0f;
    float fadeSeconds = 0.0f;
    uint32_t seed = 0;
    HIKARI::GameProjectVfxPlaybackHandle handle{};
};

// 練習の相手（カカシ）が飛ばす三日月の斬撃波。課題の流れ（TutorialFlow）が firing を入れている間、間を置いて
// 溜めて（縮む）から傾きながら大きく回り（伸びる）、回り終わった時にプレイヤーへ水平の斬撃を飛ばし、弾んで戻る。カカシにはボスと同じ黒い煙を漂わせる。当たると HP が本当に減る（下限より下げない）。回避の無敵で抜けると数え、
// ひょうたんの吸い込みで捕まえると口へ引き込んで煙を足し、数える。見た目はボスの煙の斬撃と同じエフェクト。
// 課題の流れが fireSlashes を入れている間（火を吸う課題）は炎の斬撃を撃ち、吸い取るとボスの炎の刃と同じく
// ヒョウタンが火弾になる（当たっても燃え移らせない）。
struct TutorialSlasher : HIKARI::Component {
    HIKARI_COMPONENT(TutorialSlasher, "練習の斬撃")
    NOTE("練習の的（カカシ）に付けます。撃つのは「チュートリアルの流れ」が決めます（回避・吸い込み・火を吸う・回復の"
         "課題の間）。斬撃の見た目はボスの煙の斬撃のエフェクトを、幅に合わせて縮めて使います。火を吸う課題の斬撃は"
         "「炎の斬撃のエフェクト」で出し、吸い取るとヒョウタンが火弾になります。")
    FIELD(HIKARI::VfxAsset, slashEffect, {}, "斬撃のエフェクト（ボスの煙の斬撃。局所 +X が飛ぶ向き、+Y が刃の幅）",
          HIKARI::Group("見た目"))
    FIELD(HIKARI::VfxAsset, fireSlashEffect, {},
          "炎の斬撃のエフェクト（火を吸う課題で撃つ。ボスの炎の刃 BossSlashWave。空なら斬撃のエフェクトで出す）")
    static constexpr float effectWidth = 11.0f;    // エフェクトが作られている幅 (m。斬撃の幅 ÷ これ が大きさの倍率)
    static constexpr float fadeSeconds = 0.25f;    // 斬撃が消えた後、霧が消えるまで見せる時間 (秒)
    static constexpr float impactSeconds = 0.2f;   // 当たった時に刃が砕けて散る時間 (秒)
    static constexpr float hitSpeedScale = 0.15f;  // 当たった後の霧が進む速さ（元の速さに対する割合）
    static constexpr float glowFadeSeconds = 0.1f; // 刃が消える時に光の層が縮んで消えるまで (秒)
    // 正面から見た刃の芯の線を消す角度 (度。視線と飛ぶ向きの間がこれ以下で 0)
    static constexpr float edgeOnHideDegrees = 10.0f;
    static constexpr float edgeOnFullDegrees = 30.0f; // …この角度 (度) 以上はそのままの明るさ

    FIELD(HIKARI::VfxAsset, bodySmoke, {}, "カカシに漂う黒い煙のエフェクト（ボスの胴の煙を縮めたもの。空なら出さない）",
          HIKARI::Group("カカシの煙"))
    static constexpr float bodySmokeAmount = 1.5f; // 煙の量（倍率）
    static constexpr float bodySmokeHeat = 1.0f;   // 煙の熱さ（1 で光らない）
    // プレイヤーがこの水平距離の内にいる間だけ煙を出す (m。流体域の枠を空ける)
    static constexpr float bodySmokeRange = 70.0f;

    // 撃つ前の動きの時間 (秒。溜め＋回転。終わった時に斬撃が出る。0 で動かない)
    static constexpr float windupSeconds = 1.2f;
    static constexpr float anticipateShare = 0.3f;    // そのうち溜めの割合（縮んで少し逆に回る）
    static constexpr float windupTurns = 3.0f;        // 大回転の量 (回転。整数だと元の向きで撃つ)
    static constexpr float counterTurns = 0.12f;      // 溜めで逆に回る量 (回転)
    static constexpr float windupTiltDegrees = 25.0f; // 回る間に Z 軸まわりへ傾く角度 (度。溜めでは反対へ 3 割傾く)
    static constexpr float squash = 0.3f;             // 溜めで縦に縮む量（0.3 で高さ 0.7 倍。横は太る）
    static constexpr float stretch = 0.35f;           // 回り終わりに縦に伸びる量（0.35 で高さ 1.35 倍。横は細る）
    static constexpr float recoverSeconds = 0.5f;     // 撃った後、弾みながら元の大きさへ戻るまで (秒)
    static constexpr float recoverBounces = 1.5f;     // 戻る間に弾む回数

    static constexpr float firstDelay = 1.0f; // 撃ち始めてから最初の斬撃まで (秒)
    static constexpr float interval = 2.6f;   // 斬撃の間隔 (秒。回り始めから次に回り始めるまで)
    static constexpr float speed = 14.0f;     // 飛ぶ速さ (m/s)
    static constexpr float width = 6.0f;      // 刃の幅 (m)
    static constexpr float thickness = 0.5f;  // 刃の厚み (m。当たりの太さ)
    FIELD(float, range, 30.0f, "飛ぶ距離 (m。ここで消える)", HIKARI::Range(1.0f, 200.0f), HIKARI::Step(1.0f),
          HIKARI::Group("撃ち方"))
    static constexpr float spawnForward = 1.2f; // 斬撃が生まれる所（カカシからプレイヤーの方へ、m）
    static constexpr float aimHeight = 0.2f;    // 斬撃の高さ（プレイヤーの原点から、m）
    // プレイヤーがこの水平距離より近い時は撃たない (m。生まれた所ですぐ当たらないように)
    static constexpr float minPlayerDistance = 5.0f;
    static constexpr float maxPlayerDistance = 40.0f; // プレイヤーがこの水平距離より遠い時は撃たない (m)

    static constexpr float damage = 8.0f;           // 当たった時のダメージ
    static constexpr float minHealthShare = 0.3f;   // HP をこの割合より下げない（チュートリアルで倒れないように）
    static constexpr float playerHitLow = -0.41f;   // プレイヤーの当たり：下端（原点から m）
    static constexpr float playerHitHigh = 0.95f;   // プレイヤーの当たり：上端（原点から m）
    static constexpr float playerHitRadius = 0.44f; // プレイヤーの当たり：半径 (m)

    static constexpr float absorbSmoke = 25.0f;  // 吸い込みで 1 つ吸った時にひょうたんへ入る煙
    static constexpr float catchRange = 5.0f;    // 吸える距離（口から刃の一番近い所まで、m）
    static constexpr float catchAngle = 60.0f;   // 吸える角度（吸う向きから片側、度）
    static constexpr float catchNear = 1.5f;     // 向きを問わず吸える近さ (m)
    static constexpr float pullSeconds = 0.3f;   // 捕まえた斬撃が口へ入りきるまで (秒)
    static constexpr float pullEndScale = 0.12f; // 入りきる時の大きさ（元の幅に対する割合）
    static constexpr float pullFly = 0.6f;       // 引き込みの間の刃の霧の量（飛んでいる時を 1 として）
    static constexpr float pullPinch = 0.45f;    // 入りきる時の刃の細さ（厚み・前後の倍率）
    static constexpr float biteGlow = 0.9f;      // 捕まえた瞬間に光の層を膨らませる量

    // 撃つか、撃つ斬撃を炎の斬撃にするか（課題の流れが毎 tick 入れる）。
    STATE(bool, firing, false)
    STATE(bool, fireSlashes, false)
    // 次の斬撃までの秒。
    STATE(float, cooldown, 0.0f)
    // 撃つ前に動き始めてからの秒（動いていない間は負）と、撃ってから弾んで戻る間の秒（戻っていない間は負）。
    STATE(float, windupTime, -1.0f)
    STATE(float, recoverTime, -1.0f)
    // 回避の無敵で抜けた数・吸い込みで吸った数（そのうち炎の斬撃の数）・当たった数（課題の流れが差を読む）。
    STATE(int, dodged, 0)
    STATE(int, caught, 0)
    STATE(int, fireCaught, 0)
    STATE(int, struck, 0)

    // 同時に飛ぶ斬撃は 2 つまで（1 つに流体域を 1 つ使う）。
    std::array<TutorialSlash, 2> slashes{};
    uint32_t fired = 0;
    bool wasFiring = false;
    // 置いた時の向きと大きさ（動き終わったら戻す）と、カカシの煙の再生。
    HIKARI::GameProjectQuaternion homeRotation{0.0f, 0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 homeScale{1.0f, 1.0f, 1.0f};
    bool homeSet = false;
    HIKARI::GameProjectVfxPlaybackHandle smokeHandle{};
};

} // namespace Project_TD2_2
