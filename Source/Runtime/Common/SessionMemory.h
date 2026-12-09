#pragma once

#include <array>
#include <string>

// Play の間、シーンの読み直し（やり直し）をまたいで覚えておくこと。シーンと一緒に消える部品・システムには置けないので、
// シーンをまたぐシステム（HIKARI_PERSIST。SessionMemory.cpp）が持つ。
namespace Project_TD2_2 {

// SessionMemory::fightEndCover の、タイトルの「ボス戦から」の値。
inline constexpr int kStartCover = 3;

struct SessionMemory {
    // ボスの登場を、この Play でもう始めたか（やり直しでは、初めから組み上がって立っている）。
    bool bossIntroSeen = false;
    // チュートリアルを終えたか（やり直しでは課題を出さず、門を開けておく）。
    bool tutorialDone = false;
    // 最後に渡り終えた島の渡りの物体の名前（やり直しでは、その渡りの戻り場所から始める。空なら初めの所から）。
    std::string crossedStage;
    // タイトルで「はじめる」を押した（次の場面の開幕の演出が 1 度だけ読んで消す）。
    bool openingPending = false;
    // 開幕の演出を、この Play でもう流したか（やり直しでは流さない）。
    bool openingSeen = false;
    // 決着の画面がやり直す前に沈んだ覆いの色（0 なし、1 負け、2 勝ち、3 タイトルの「ボス戦から」）。やり直した後の
    // 場面の決着の画面が、同じ色から明けて 0 へ戻す。3 の時の色は startCoverColor（タイトルが沈んだ色。RGB）。
    int fightEndCover = 0;
    float startCoverColor[3] = {0.0f, 0.0f, 0.0f};
    // タイトルで「ボス戦から」を選んだ（次の場面のチュートリアルが 1 度だけ読んで消し、ボスの島の戻り場所へ移す）。
    bool bossStartPending = false;
    // 負けた後に「第 n 形態から」を選んだ時の段（2 以上。0 は頼みなし）。次の場面のボスが 1 度だけ読んで消す。
    int restartStage = 0;
    // 戦いの時計：形態ごとに戦った秒（[1]〜[3]。[0] は使わない）。演出・ポーズの間は進まない（Flow/BattleClock）。
    std::array<float, 4> stageSeconds{};
    // 次に戦いが始まった時に、どの形態から時計を 0 に戻すか（1 なら全部。「第 n 形態から」のやり直しでは n にし、
    // それより前の形態の秒は残す）。
    int clockFromStage = 1;
};

// いまの Play の覚え書き。Play が始まっていない・終わった後は nullptr。
SessionMemory* CurrentSessionMemory() noexcept;

} // namespace Project_TD2_2
