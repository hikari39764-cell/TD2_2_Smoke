#pragma once

#include <cstdint>

#include "../Flow/FlowComponent.h"

namespace Project_TD2_2 {

// 戦いの HUD に渡す 1 フレームぶんの値。戦いの流れ（FlowSystem）が、ゲーム全体の値（Params）と部品の項目から集める。
struct HudInput {
    float playerHealth = 0.0f;
    float playerMaxHealth = 0.0f;
    float playerStamina = 0.0f;
    float playerMaxStamina = 0.0f;
    int healCharges = 0;
    // 炎上の残り秒数（燃えていなければ 0）。
    float playerBurn = 0.0f;
    float gourdSmoke = 0.0f;
    float gourdCapacity = 0.0f;
    // 火弾の残り秒数（火弾でなければ 0）と、火弾の長さ（ヒョウタンの fireShotDuration）。
    float fireShotSeconds = 0.0f;
    float fireShotDuration = 0.0f;
    // 満杯で吸えないまま吸い込みを続けている秒数（Gourd.Blocked。吸えている・吸っていない間は 0）。
    float gourdBlocked = 0.0f;
    // 空撃ち（押したのに撃てなかった）の数（砲撃の部品が数える。増えたフレームから光らせる）。
    uint64_t shotDryFires = 0;
    // ボスのいまの条の HP・最大 HP、いまの条が何本目か、その条に入ってからの秒（Boss.*）。
    float bossHealth = 0.0f;
    float bossMaxHealth = 0.0f;
    int bossPhase = 1;
    float bossPhaseSeconds = 0.0f;
    // プレイヤーの HUD を出すか（登場・変わり目・締めの演出の間、開幕の演出の間、決着の後は出さない）と、ボスの条を
    // 出すか（戦いの間で、ボスが「出す」と書いている間）。
    bool playerShown = false;
    bool bossShown = false;
    // ボスの名前を出すか（登場の演出で大剣を抜いてから・変わり目の演出で一閃が爆ぜてから、演技が済むまで。
    // Boss.NameShown）と、どの名前か（1：第一形態、2：第二形態）。名前が出ている間と消えていく間は、ボスの条を出さない
    // （名前が消えきってから条が開く）。
    bool bossNameShown = false;
    int bossNameStage = 1;
    // 戦いの流れの段階と、やり直すまでの秒（負け・勝ちの段階の時）。
    FlowPhase phase = FlowPhase::Waiting;
    float restartSeconds = 0.0f;
    // 負けた後にやり直しの選び（RetryMenu）がある場面か、もう選ばれたか、選ばれたのがタイトルに戻るか。選びがある時は、
    // 決着の画面は時刻で覆いへ沈まず、選びが出たら横帯と字を消し、選ばれたら覆う。
    bool retryMenu = false;
    bool retryChosen = false;
    bool retryToTitle = false;
    // 場面の始めの置き直しが済んでいない（固定 tick が kSettleTicks 進むまでと、プレイヤーのカメラが置き直した体の後ろへ
    // 据わって落ち着くまで）。やり直し・「ボス戦から」の後の明けは、これが下りるまで覆ったまま待つ。
    bool settling = false;
    // 前のフレームからの実時間の秒（ヒットストップ・遅回しに引っ張られない）。
    float dt = 0.0f;
};

} // namespace Project_TD2_2
