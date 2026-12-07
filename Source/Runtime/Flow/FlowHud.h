#pragma once

#include "HIKARI/Project/UiView.h"
#include "../Ui/SpriteFont.h"
#include "FlowComponent.h"

namespace Project_TD2_2 {

// HUD に出す値。ゲーム全体の値（Params）から集めたものを渡す。
struct FlowHudValues {
    float playerHealth = 0.0f;
    float playerMaxHealth = 0.0f;
    float playerStamina = 0.0f;
    float playerMaxStamina = 0.0f;
    int healCharges = 0;
    // 炎上の残り秒数（燃えていなければ 0）。
    float playerBurn = 0.0f;
    float gourdSmoke = 0.0f;
    float gourdCapacity = 0.0f;
    // 火弾の残り秒数（火弾でなければ 0）と、火弾の長さ（残りの条の分母。ヒョウタンの fireShotDuration）。
    float fireShotSeconds = 0.0f;
    float fireShotDuration = 0.0f;
    // 満杯で吸えないまま吸い込みを続けている秒数（Gourd.Blocked。吸えている・吸っていない間は 0）。
    float gourdBlocked = 0.0f;
    // 1 発の煙（ヒョウタン砲撃の smokeCost。煙の条の目盛りの間隔。砲撃が無ければ 0）。
    float shotSmokeCost = 0.0f;
    // 最後の空撃ち（押したのに撃てなかった）からの秒と、足りなかったのがスタミナか（偽なら煙）。
    float dryFireSeconds = 1000.0f;
    bool dryFireStamina = false;
    float bossHealth = 0.0f;
    float bossMaxHealth = 0.0f;
    // ボスのいまのフェーズ（いまの条が何本目か）と、その条に入ってからの秒（Boss.Phase・Boss.PhaseSeconds）。
    int bossPhase = 1;
    float bossPhaseSeconds = 0.0f;
};

// 戦いの HUD。条と印は矩形（単色の画像）、ボスの名前はスプライトフォントで、毎フレーム出す。
class FlowHud final {
public:
    // 左上の条（HP・煙・スタミナ）と左下の回復の残り、火弾の間だけ煙の下の残り時間の条。
    // 出せなかった矩形があれば false。
    static bool DrawPlayer(const HIKARI::UiView& ui, const Flow& flow, const FlowHudValues& values);
    // ボスの HP の条（画面の下の中央）。フェーズ 1 は灰白、フェーズ 2 は火の橙で、2 本目は左から満ちて戻る。
    static bool DrawBoss(const HIKARI::UiView& ui, const Flow& flow, const FlowHudValues& values);
    // ボスの HP の条の上の名前。alpha は画面の色が掛かるのに合わせて薄くするための割合。
    static void DrawBossName(SpriteFont& font, const Flow& flow, float alpha);
    // 画面全体の色（負け・勝ちの段階の fade が 0 を超えている間）。
    static bool DrawFade(const HIKARI::UiView& ui, const Flow& flow, float fade);
};

} // namespace Project_TD2_2
