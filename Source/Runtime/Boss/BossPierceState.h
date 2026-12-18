#pragma once

#include "HIKARI/Project/WorldView.h"

namespace Project_TD2_2 {

// 設定ではなく、貫通の型のいまの様子を持つ（設定の項目は BossComponent.h の pierce*）。規則（BossPierce）が固定 tick
// ごとに書き、見た目（エフェクト）は読むだけ。保存しない。
struct BossPierceState {
    // いまの技が貫通の型か（技を始めた tick に立て、別の技・打ち切り・待機で下ろす）。
    bool active = false;
    // 向きと長さを決めた（追尾を止める F を過ぎた）。
    bool locked = false;
    // 駆けている間（決めた F から、クリップの進みが止まる F まで）。エフェクトの合図。
    bool dashing = false;
    // 駆け終えた（止まった所の後始末と記録を済ませた）。
    bool ended = false;
    // 駆ける起点と終点（地面の高さ。終点は場の縁で縮めた後）、向き（水平の長さ 1）、進み（0〜1）。
    HIKARI::GameProjectFloat3 from{};
    HIKARI::GameProjectFloat3 to{};
    HIKARI::GameProjectFloat3 direction{0.0f, 0.0f, 1.0f};
    float progress = 0.0f;
    // 駆ける長さ (m) と、場の縁で縮めた長さ (m)。
    float length = 0.0f;
    float shortened = 0.0f;
    // クリップの中で駆ける向き（rad。体の正面から右へ正）と、いま体へ足している回し（rad。boss.spin へ写す）。
    float travelAngle = 0.0f;
    float spin = 0.0f;
    // 技を始めてからの F で、向きを決める F・駆け終える F。クリップの進みの曲線を使うか。
    int lockFrame = 0;
    int endFrame = 0;
    bool curve = false;
    // 駆ける間に技の時計を進める速さ（倍。表の「駆ける速さ 倍」かボスの pierceDashRate を、決めた F で写す）と、進めきれていない F の端数。
    float rate = 1.0f;
    float clock = 0.0f;
    // 体の当たりをもう見たか（当たっても転がりで抜けられても 1 回だけ）と、当たったか。
    bool bodyChecked = false;
    bool bodyHit = false;
    // 火の跡をここまで塗った（地面の点）。
    HIKARI::GameProjectFloat3 trailFrom{};
};

} // namespace Project_TD2_2
