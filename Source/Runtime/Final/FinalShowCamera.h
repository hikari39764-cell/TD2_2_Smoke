#pragma once

#include "HIKARI/Project/ValueTypes.h"
#include "FinalPhaseComponent.h"

namespace Project_TD2_2 {

struct Player;

// 第 3 段階の入りの演出の後の、ゲームのカメラ（雲に乗ったカメラ）への渡し（変わり目の演出の BossPhaseShiftCamera と
// 同じやり方）。渡しの段の間、演出の資産が最後に見せていたカメラの姿勢から、ゲームのカメラへ滑らかに混ぜる重みを
// プレイヤーのカメラへ渡す。ゲームのカメラは state.focus（大蛇の頭）へ向けておく。
namespace FinalShowCamera {

// 渡しの頼みの中身（入りと締めの演出が同じ決まりで使う）。
struct Handoff {
    // 資産を流している間（同じ頼みを重み 0 で出しておく）と、渡しの段の間。
    bool showing = false;
    bool settling = false;
    // 演出の資産が最後に見せたカメラの姿勢（無ければ頼まない）。
    bool filmValid = false;
    HIKARI::GameProjectFloat3 filmEye{};
    HIKARI::GameProjectFloat3 filmTarget{};
    float filmFov = 1.0f;
    // 入りの最後の咆哮で吹き飛ばす時：にらむカットのまま blastCut 秒、吹き飛ぶカット（blastEye・blastTarget・
    // blastFov）を blastShot 秒見せてから、blastBlend 秒でゲームのカメラへ混ぜる。
    bool blast = false;
    float blastCut = 0.0f;
    float blastShot = 0.0f;
    float blastBlend = 0.0f;
    HIKARI::GameProjectFloat3 blastEye{};
    HIKARI::GameProjectFloat3 blastTarget{};
    float blastFov = 1.0f;
    // 吹き飛ぶカットの後の、ひょうたんの目覚めのカット（awakenShot 秒。0 は無し。そのあと混ぜる）と、そのカメラを出しているか
    // （規則がプレイヤーを置き直したフレームから）。
    float awakenShot = 0.0f;
    bool awakenCut = false;
    HIKARI::GameProjectFloat3 awakenEye{};
    HIKARI::GameProjectFloat3 awakenTarget{};
    float awakenFov = 1.0f;
    // 渡しの段に入ってからの秒と、渡し切る秒。
    float settleClock = 0.0f;
    float settleSeconds = 0.0f;
    // ゲームのカメラが向いておく所。
    HIKARI::GameProjectFloat3 focus{};
};

// 演技と渡しの段の間、このフレームの姿勢と重みをプレイヤーへ渡す。
void Submit(const Handoff& handoff, Player& player);
// 演技と渡しの段の間、このフレームの姿勢をプレイヤーへ渡す（描画のフレームごと。FinalPhaseShow::Update の後）。
void Update(const FinalPhase& final, Player& player);

} // namespace FinalShowCamera
} // namespace Project_TD2_2
