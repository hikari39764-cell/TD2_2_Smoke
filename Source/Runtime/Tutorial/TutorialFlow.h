#pragma once

#include "HIKARI/Game.h"
#include "HIKARI/Project/VfxView.h"
#include "../Player/Player.h"

namespace Project_TD2_2 {

// チュートリアルの課題の流れ。歩く・見回す → ダッシュ → ロックオン → 撃つ → 土の煙を吸う → 斬撃を回避 →
// 斬撃を吸う → 火を吸う（炎の斬撃を吸う・火弾を当てる）→ 回復 の順に、実際にやると次へ進む。回避・吸い込み・
// 火を吸う・回復の課題の間は、練習の的の「練習の斬撃」に撃たせる（火を吸う課題では炎の斬撃）。全部終わると壁
// （StageBarrier）を開ける。土の場の煙（流体）もここで出し、終わって離れたら止める。画面の文は同じ物体の
// TutorialHud が描く。
struct TutorialFlow : HIKARI::Component {
    HIKARI_COMPONENT(TutorialFlow, "チュートリアルの流れ")
    NOTE(
        "課題は 歩く・見回す → ダッシュ → ロックオン → 撃つ → 土の煙を吸う → 斬撃を回避 → 斬撃を吸う → 火を吸う → "
        "回復 の順で、"
        "実際にやると次へ進みます。斬撃は練習の的に付けた「練習の斬撃」が撃ちます（当たると HP が本当に減ります）。"
        "火を吸う課題では炎の斬撃を撃ち、吸うと火弾になります。火弾を的に当てるとできます（切れたらもう一度吸わせます）。"
        "全部終わると「終わると開く壁」の通れない壁を開けます。画面の文は同じ物体の「チュートリアルの画面」が描きます。")
    FIELD(HIKARI::Entity, gate, {}, "終わると開く壁（通れない壁の部品を持つ物体）", HIKARI::Group("つなぎ"))
    FIELD(HIKARI::Entity, target, {}, "練習の的（ロックオンと撃つ課題の相手。「練習の斬撃」も付ける）")
    FIELD(
        HIKARI::Entity, restartCrossing, {},
        "終えた後に負けたら、この島の渡りを渡り終えたことにしてやり直す（その渡りの戻り場所から始める。空なら初めの所から）")
    FIELD(HIKARI::VfxAsset, fieldFog, {}, "土の場の煙のエフェクト（流体。空なら出さない）", HIKARI::Group("土の場の煙"))
    FIELD(HIKARI::Entity, fieldFogAt, {}, "煙の真ん中に置く物体（空なら練習の的の所）")
    static constexpr float fieldFogAmount = 0.25f; // 煙の濃さ（エフェクトの入力 amount。地面の霧の既定は 0.1）
    // 全部終わった後、プレイヤーがこの水平距離より離れたら煙を止める (m。流体域の枠を空ける)
    static constexpr float fieldFogStopDistance = 50.0f;
    static constexpr float walkMeters = 8.0f;    // 歩く課題：歩く距離 (m)
    static constexpr float lookDegrees = 180.0f; // 見回す課題：カメラを回す角度の合計 (度)
    static constexpr float dashMeters = 10.0f;   // ダッシュの課題：走る入力を押して走る距離 (m)
    static constexpr int shotHits = 1;           // 撃つ課題：的に当てる数
    static constexpr float absorbSmoke = 20.0f;  // 土の煙を吸う課題：ひょうたんに溜める煙の量（容量は 100）
    static constexpr int dodgeCount = 1;         // 斬撃を回避する課題：回避の無敵で斬撃を抜ける数
    static constexpr int swallowCount = 1;       // 斬撃を吸う課題：吸い込みで斬撃を吸う数
    static constexpr int fireShotHits = 1;       // 火を吸う課題：的に当てる火弾の数
    // 火を吸う課題：火弾が切れてから、飛んでいる火弾が当たるのを待つ間 (秒)。過ぎても当たらなければ、炎の斬撃を
    // 吸う目標を戻し、カカシにもう一度撃たせる。
    static constexpr float fireShotGraceSeconds = 1.5f;
    FIELD(bool, restoreAfterHeal, true, "回復の課題の後で、HP と回復の回数を満たす（ボス戦へ持ち越さない）",
          HIKARI::Group("課題の量"))
    static constexpr float clearSeconds = 1.2f; // 課題ができてから次の課題へ移るまで (秒。この間に文が薄れて消える)
    // 1 tick でこれより大きく動いたら歩いた距離に数えない (m。置き直し除け)
    static constexpr float moveTeleportMeters = 3.0f;
    FIELD(bool, debugSkip, true, "デバッグ：押さえる入力を押しながら飛ばす入力を押すと、課題を全部終えたことにする",
          HIKARI::Group("デバッグ"),
          HIKARI::Tip("既定は Shift（Gameplay.Sprint）を押しながら P（Gameplay.Menu）。壁が開き、HP と回復の回数が"
                      "満ちて、負けた後のやり直しもボスの島から始まります。"))
    FIELD(bool, debugSkipWarp, true, "…飛ばした時、ボスの島の戻り場所（やり直しの渡りの戻り場所）へ移る",
          HIKARI::Tip("負けた後のやり直しと同じく、渡り終えたことにして（後ろの壁を閉じ、渡ってきた側を霧で覆う）、"
                      "渡りの戻り場所に置きます。課題を終えた後でも、渡る前ならこの入力で移れます。"))
    FIELD(std::string, debugSkipAction, "Gameplay.Menu", "…飛ばす入力（行動 id。押した瞬間）")
    FIELD(std::string, debugSkipHoldAction, "Gameplay.Sprint", "…押さえる入力（行動 id。空なら飛ばす入力だけで飛ぶ）")

    // いまの課題（0 から。9 で全部終わり）。
    STATE(int, step, 0)
    // 課題の中の 2 つまでの目標の、いまの量（目標の量に届くとできた）。
    STATE(float, goalA, 0.0f)
    STATE(float, goalB, 0.0f)
    // いまの課題が始まってからの時間。
    STATE(float, stepTime, 0.0f)
    // できてからの時間（できていない間は負）。
    STATE(float, clearTime, -1.0f)
    // 全部終わってからの時間（終わっていない間は負）。
    STATE(float, doneTime, -1.0f)

    // 前の tick の様子（差を数える）。
    bool started = false;
    HIKARI::GameProjectFloat3 lastPosition{};
    HIKARI::GameProjectFloat3 lastForward{};
    PlayerState lastState = PlayerState::Normal;
    int seenHits = 0;
    int seenDodged = 0;
    int seenCaught = 0;
    int seenFireCaught = 0;
    int seenFireHits = 0;
    float lastSmoke = 0.0f;
    bool healSeen = false;
    // 火を吸う課題：炎の斬撃を吸った後、火弾が切れてからの秒。
    float fireLapse = 0.0f;
    // デバッグで飛ばす入力を受けた（描画のフレームで読み、次の固定 tick で飛ばす）。
    bool debugSkipRequested = false;
    // 土の場の煙の再生。
    HIKARI::GameProjectVfxPlaybackHandle fieldFogHandle{};
    bool fieldFogStopped = false;
};

} // namespace Project_TD2_2
