#pragma once

namespace Project_TD2_2 {

// 条の見せ方の動き（実行時の状態。保存しない）。値は満ちた時を 1 とする割合。
struct HudBarMotion {
    bool primed = false;
    // 描く中身の割合と、その後ろに残す残りの割合（中身より短くはならない）。
    float shown = 0.0f;
    float trail = 0.0f;
    // 前のフレームに渡された割合。
    float last = 0.0f;
    // 残りが止まっている残りの秒と、縮み始めた所・縮み始めてからの秒（負は縮んでいない）。
    float holdLeft = 0.0f;
    float shrinkFrom = 0.0f;
    float shrinkSeconds = -1.0f;
    // 減った直後の強さ（減ったフレームに 1、hitSeconds で 0 へ）。揺れ・光りに使う。
    float hit = 0.0f;
};

// 条の動きの速さ。
struct HudBarTiming {
    // 減った後、残りを止めておく秒と、それから中身まで縮む秒。
    float holdSeconds = 0.5f;
    float shrinkSeconds = 0.4f;
    // 増えた時、中身が条の端から端まで伸びるのにかかる秒（0 で一度に）。
    float growSeconds = 0.5f;
    // 増えた時、行き先まで先に残りを出しておく（回復で、これから満ちる所を淡く見せる）。
    bool trailLeadsGrowth = true;
    float hitSeconds = 0.25f;
};

class HudBar final {
public:
    // 1 フレーム進める。ratio はいまの割合（0〜1）、dt は実時間の秒。
    static void Step(HudBarMotion& motion, float ratio, const HudBarTiming& timing, float dt);
    // 動きを止めて、中身と残りを ratio に合わせる。
    static void Reset(HudBarMotion& motion, float ratio);
};

} // namespace Project_TD2_2
