#pragma once

#include "GourdShotComponent.h"

namespace Project_TD2_2 {

class GourdShotVisuals final {
public:
    // 規則側（固定 tick）から、一度だけ鳴らすエフェクトを予約する。direction は砲口の資産の +X を向ける世界方向。
    // fire は火弾の発射・命中（火弾用の資産で出す）。scale は資産ごとの倍率に掛ける割合。awakened は目覚めた砲撃の
    // 発射・命中（目覚めた砲撃の資産で出し、粒子の爆風を重ねる）。domain が偽なら、流体の域を持つ資産は出さない。
    static void QueueBurst(GourdShot& shot, GourdBurstKind kind, bool fire, HIKARI::GameProjectFloat3 position,
                           HIKARI::GameProjectFloat3 direction, float scale, bool awakened = false, bool domain = true,
                           bool head = false);
    // 演出から：このフレーム、口へ amount の強さで吸い込ませる（霧の筋と、全画面の寄り。目覚める前でも出る。毎フレーム頼む）。
    // 演出：ひょうたんから離れた所を暗く沈める強さ（0〜1。毎フレーム頼む。いちばん強い物を使う）。
    static void RequestHush(GourdShot& shot, float amount) {
        shot.showHush = amount > shot.showHush ? amount : shot.showHush;
    }
    static void RequestGather(GourdShot& shot, float amount) {
        shot.showGather = amount > shot.showGather ? amount : shot.showGather;
        shot.showPull = amount > shot.showPull ? amount : shot.showPull;
    }
    // 演出から：目覚めた合図（口から屈折の輪と閃きが広がる。全画面の効果）。
    static void NotifyIgnite(GourdShot& shot) {
        ++shot.awakenIgniteSerial;
        shot.igniteBurstPending = shot.awakenIgniteBurst;
    }
    static void Update(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot);
    static void Render(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot, uint32_t& fluidCount);
    static void Stop(HIKARI::WorldView& world, GourdShot& shot);
};

} // namespace Project_TD2_2
