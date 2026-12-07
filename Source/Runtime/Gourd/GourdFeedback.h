#pragma once

#include <cstdint>

#include "HIKARI/Project/ValueTypes.h"

namespace Project_TD2_2 {

// 発射規則から独立した見た目と手応え。GourdShot がデータとして所有する。
struct GourdFeedback {
    // 発射のたびに、カメラを短く後ろへ押し戻す。後退の幅・視野角・揺れ幅・戻るまでの F・色ずれの幅は、発射のたびに
    // GourdShot の「発射の手応え」の項目から写す（押し続けの連射の 2 発目からは弱めた値）。
    int cameraFrames = 10;
    float cameraKickDistance = 0.16f;
    float cameraShakeAmplitude = 0.03f;
    float cameraShakeFrequency = 26.0f;
    float cameraFovDegrees = 1.4f;
    int chromaFrames = 5;
    float chromaPixels = 1.8f;
    float chromaContrast = 0.04f;
    int rumbleFrames = 14;
    float rumbleLow = 0.85f;
    float rumbleHigh = 0.5f;
    // 火弾の倍率はカメラの後退と視野角にだけ掛ける。
    float fireCameraScale = 1.6f;
    float fireChromaScale = 1.5f;
    float fireRumbleScale = 1.4f;
    float dryFireKickDistance = 0.05f;
    int dryFireKickFrames = 3;
    int dryFireRumbleFrames = 5;
    float dryFireRumble = 0.2f;

    uint64_t observedShots = 0;
    uint64_t observedDryFires = 0;
    float ageSeconds = 0.0f;
    bool active = false;
    HIKARI::GameProjectFloat3 direction{};
    // いまの発射の、カメラ（後退幅・視野角）と色ずれの倍率。火弾なら fire〜Scale、ふだんの弾は 1。
    float cameraScale = 1.0f;
    float chromaScale = 1.0f;
    // 前のフレームにヒョウタンが火弾の状態だったか（始まりの合図を 1 回だけ出すため）。
    bool observedFireShot = false;
};

} // namespace Project_TD2_2
