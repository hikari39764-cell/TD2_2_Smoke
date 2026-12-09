#pragma once

#include <string>
#include <vector>

#include "HIKARI/Game.h"
#include "../Ranking/RankingStore.h"

namespace Project_TD2_2 {

// タイトル画面（配置は「縦に吊るす」）。暗い地の右寄りに、漢字の題字の「霧」と「咲」を縦に重ね、上から細い線で
// 吊るす。その左に英字の題字（KIRISAKI）を縦向きに置き、左下にボタン（はじめる・ランキング・設定・やめる）を縦に並べる。
// 霧と咲は一枚の題字の絵を左右に分けて描く。ボタンはエンジンの Ui::Button を押せる範囲に使い、字は同じ物体の
// SpriteFont で描く。マウスで押すほか、ゲームパッド・キーボード（UI の入力：上下で選び、決定で押す）でも選べる。
// はじめるを押すと、ボタンが「チュートリアルから・ボス戦から・戻る」に替わる。ランキングを押すと、同じ物体の
// 「ランキングの表」で順位表を開く（戻る・取り消しの入力で閉じる）。
// 地は 3D の場面（Title の場面のカメラ・黒い空の環境・流れ落ちる煙の特殊効果）で、この部品はその上に描く。
struct TitleScreen : HIKARI::Component {
    HIKARI_COMPONENT(TitleScreen, "タイトル画面")
    NOTE("同じ物体の「スプライトフォント」でボタンの字を描きます。ボタンの文を変えて新しい字が要る時は、"
         "Tools/SpriteFont/TitleFont.chars.txt に字を足してツールを流し直してください（字が無いと描かれません）。"
         "画面は 1920 × 1080 の論理ピクセルで置きます。")
    FIELD(HIKARI::Texture, kanjiImage, {}, "漢字の題字（霧咲、横に 2 字並んだ絵）", HIKARI::Group("漢字の題字"))
    FIELD(float, kanjiHeight, 340.0f, "1 字の高さ (px)", HIKARI::Range(10.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, kanjiAspect, 2.115f, "絵の 横 ÷ 縦（絵を替えたら合わせる。今の絵は 495 × 234）",
          HIKARI::Range(0.05f, 20.0f), HIKARI::Step(0.001f))
    FIELD(float, kanjiSplit, 0.51f, "絵の中で霧と咲を分ける横の位置（左端 0、右端 1。字の間の空きに合わせる）",
          HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.005f))
    FIELD(float, kanjiCenterX, 1440.0f, "縦に重ねた字の真ん中の横の位置 (px)", HIKARI::Range(0.0f, 1920.0f),
          HIKARI::Step(1.0f))
    FIELD(float, kanjiTopY, 176.0f, "霧の上端の縦の位置 (px)", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, kanjiGap, 8.0f, "霧と咲の間 (px)", HIKARI::Range(-200.0f, 400.0f), HIKARI::Step(1.0f))
    FIELD(HIKARI::Color, kanjiColor, (HIKARI::Color{0.95f, 0.94f, 0.91f, 0.94f}), "漢字の題字の色（薄さは a）")
    FIELD(float, threadWidth, 2.0f, "吊るす線の太さ（0 で消す、px）", HIKARI::Range(0.0f, 20.0f), HIKARI::Step(0.5f))
    FIELD(float, threadGap, 36.0f, "吊るす線の下端と霧の上端の間 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(HIKARI::Color, threadColor, (HIKARI::Color{0.353f, 0.337f, 0.302f, 1.0f}), "吊るす線の色")

    FIELD(HIKARI::Texture, logoImage, {}, "英字の題字（KIRISAKI）", HIKARI::Group("英字の題字"))
    FIELD(float, logoLength, 504.0f, "英字の題字の長さ（回す前の幅、px）", HIKARI::Range(10.0f, 1920.0f),
          HIKARI::Step(1.0f))
    FIELD(float, logoAspect, 6.281f, "絵の 横 ÷ 縦（絵を替えたら合わせる。今の絵は 1206 × 192）",
          HIKARI::Range(0.05f, 50.0f), HIKARI::Step(0.001f))
    FIELD(float, logoCenterX, 1144.0f, "英字の題字の真ん中の横の位置 (px)", HIKARI::Range(0.0f, 1920.0f),
          HIKARI::Step(1.0f))
    FIELD(float, logoCenterY, 452.0f, "英字の題字の真ん中の縦の位置 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, logoRotation, 90.0f, "英字の題字の回し（度。90 で上から下へ読む縦向き、0 で横向き）",
          HIKARI::Range(-180.0f, 180.0f), HIKARI::Step(1.0f))
    FIELD(HIKARI::Color, logoColor, (HIKARI::Color{0.93f, 0.91f, 0.86f, 0.55f}), "英字の題字の色（薄さは a）")

    FIELD(std::string, startText, "はじめる", "はじめるボタンの文", HIKARI::Group("ボタン"))
    FIELD(std::string, rankingText, "ランキング", "ランキングボタンの文（同じ物体の「ランキングの表」で順位表を開く）")
    FIELD(std::string, settingsText, "設定", "設定ボタンの文（同じ物体の「設定画面」を開く）")
    FIELD(std::string, quitText, "やめる", "やめるボタンの文")
    FIELD(std::string, tutorialStartText, "チュートリアルから",
          "はじめるの後のボタンの文：チュートリアル（開幕の演出）から始める",
          HIKARI::Tip("はじめるを押すと、ボタンがこの 3 つ（チュートリアルから・ボス戦から・戻る）に替わります。"))
    FIELD(std::string, bossStartText, "ボス戦から",
          "…ボス戦から始める（開幕の演出とチュートリアルを飛ばし、ボスの島の入口から）")
    FIELD(std::string, backText, "戻る",
          "…はじめるを押す前のボタンへ戻る（UI の取り消しの入力でも戻る）。順位表を閉じる時の文も同じ")
    FIELD(HIKARI::SceneAsset, startScene, {}, "はじめるで移る場面")
    FIELD(float, buttonLeftX, 160.0f, "ボタンの左端（選んでいる印の棒の位置、px）", HIKARI::Range(0.0f, 1920.0f),
          HIKARI::Step(1.0f))
    FIELD(float, buttonTopY, 680.0f, "一つ目のボタンの真ん中の縦の位置 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, buttonGap, 96.0f, "ボタンとボタンの間（真ん中から真ん中まで、px）", HIKARI::Range(0.0f, 500.0f),
          HIKARI::Step(1.0f))
    FIELD(float, textSize, 38.0f, "ボタンの字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, letterSpacing, 0.32f, "字の間に足す空き（字の大きさに対する割合）", HIKARI::Range(0.0f, 2.0f),
          HIKARI::Step(0.01f))
    FIELD(float, buttonWidth, 520.0f, "ボタンの押せる幅（左端から、px。一番長い文「チュートリアルから」が入る幅）", HIKARI::Range(10.0f, 1920.0f),
          HIKARI::Step(1.0f))
    FIELD(float, buttonHeight, 88.0f, "ボタンの押せる高さ (px)", HIKARI::Range(10.0f, 500.0f), HIKARI::Step(1.0f))
    FIELD(HIKARI::Color, textColor, (HIKARI::Color{0.62f, 0.604f, 0.561f, 1.0f}), "選んでいないボタンの字の色")
    FIELD(HIKARI::Color, selectedColor, (HIKARI::Color{0.961f, 0.933f, 0.863f, 1.0f}), "選んでいるボタンの字の色")
    FIELD(float, markWidth, 4.0f, "選んでいる印（字の左の縦の棒）の太さ (px)", HIKARI::Range(0.0f, 40.0f),
          HIKARI::Step(0.5f))
    FIELD(float, markHeight, 40.0f, "…印の高さ (px)", HIKARI::Range(0.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, markGap, 32.0f, "…印と字の間 (px)", HIKARI::Range(0.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(HIKARI::Color, markColor, (HIKARI::Color{0.788f, 0.655f, 0.486f, 1.0f}), "…印の色")

    FIELD(HIKARI::Color, backColor, (HIKARI::Color{0.039f, 0.039f, 0.047f, 0.0f}),
          "画面の地の色（a が 0 なら塗らずに、後ろの 3D の場面（黒い空と煙）を見せる）", HIKARI::Group("地と間"))
    FIELD(HIKARI::Color, glowColor, (HIKARI::Color{0.15f, 0.15f, 0.17f, 0.8f}),
          "題字の後ろの、ぼけた明るみの色（消すなら a を 0）")
    FIELD(float, glowCenterX, 1460.0f, "…明るみの真ん中の横の位置 (px)", HIKARI::Range(-1920.0f, 3840.0f),
          HIKARI::Step(1.0f))
    FIELD(float, glowCenterY, 540.0f, "…明るみの真ん中の縦の位置 (px)", HIKARI::Range(-1080.0f, 2160.0f),
          HIKARI::Step(1.0f))
    FIELD(float, glowWidth, 1700.0f, "…明るみの幅 (px)", HIKARI::Range(0.0f, 6000.0f), HIKARI::Step(10.0f))
    FIELD(float, glowHeight, 1600.0f, "…明るみの高さ (px)", HIKARI::Range(0.0f, 6000.0f), HIKARI::Step(10.0f))
    FIELD(float, blackHoldSeconds, 1.5f,
          "始めに黒のまま待つ時間（後ろの 3D の煙ができあがるまで。この間はボタンも受けない。秒）",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, fadeInSeconds, 1.2f, "黒のまま待った後、黒から現れる時間 (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.1f))
    FIELD(float, fadeOutSeconds, 0.8f, "やめるを押してから黒くなりきるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.1f))
    FIELD(float, startLeaveSeconds, 1.8f,
          "はじめるを押してから覆いきって移るまで (秒。この間、カメラも物も動かさず、右の煙だけが画面いっぱいへ広がる)",
          HIKARI::Range(0.0f, 20.0f), HIKARI::Step(0.1f), HIKARI::Group("はじめるの後"))
    FIELD(HIKARI::Color, leaveColor, (HIKARI::Color{0.92f, 0.90f, 0.87f, 1.0f}),
          "はじめるを押した後に画面を覆う色（開幕の演出の覆いの色と同じにする）",
          HIKARI::Tip("やめるを押した後は、これまでどおり黒で覆います。"))
    FIELD(float, leaveCoverStart, 0.55f, "…覆い始める所（覆いきるまでの時間に対する割合。それまでは煙だけが広がる）",
          HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.01f))
    FIELD(float, titleFadeSeconds, 0.35f,
          "…題字（漢字・英字）と吊るす線が消えるまで (秒。押してすぐ薄れ始め、煙が広がる前に消える。0 ですぐ消す)",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.05f))
    FIELD(
        HIKARI::VfxAsset, floodEffect, {},
        "はじめるを押した時に 1 度出す、煙を広げる効果（空なら出さない。場面に置いた空の域 Title Flood Domain へ注ぐ）")
    FIELD(HIKARI::Entity, floodAt, {}, "…効果を出す物体の位置（空ならこの物体の位置）")
    FIELD(float, floodSweepSeconds, 1.2f,
          "…広がる煙が、画面の右の端から左の端まで届く時間 (秒。暗い色の物を、煙が届く頃に薄れさせるのに使う)",
          HIKARI::Range(0.1f, 20.0f), HIKARI::Step(0.1f))
    FIELD(float, floodSoftSeconds, 0.4f,
          "…煙が届いた所の暗い色の物（吊るす線・ボタン）が薄れて消えるまで (秒。白い煙の上に暗く残さない)",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.05f))

    FIELD(HIKARI::Sound, music, {}, "タイトルで流す曲（空なら流さない）", HIKARI::Group("音"))
    FIELD(float, musicFadeSeconds, 2.0f, "…曲が上がるまでの時間 (秒。やめるの後は、覆いきるまでで消える)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, startMusicOutSeconds, 1.5f,
          "はじめるの後、煙で覆いきってから曲が消えきるまで (秒。その間は覆ったまま待ち、消えきってから場面を移る。"
          "次の場面の空島の曲は、チュートリアルからは開幕の着地の後、ボス戦からは場面の始めに上がる)",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.1f))

    void OnStart() override;
    void Update(float dt) override;
    void OnDestroy() override;

    // 動いている間の状態（保存しない）。
    int selected = 0;
    int chosen = -1;          // 押して場面を離れるボタン（-1 はまだ。はじめるは 0、やめるは 3）
    bool startMenu = false;   // はじめるの後の選び（チュートリアルから・ボス戦から・戻る）を出している
    bool fromBoss = false;    // ボス戦から始める
    bool rankingOpen = false; // 順位表を開いている
    std::vector<RankingEntry> ranking;
    float time = 0.0f;      // 始まってから（1 フレームに数える時間には上限がある）
    float leaveTime = 0.0f; // 押してから
    bool navigateHeld = false;
    bool left = false;
    HIKARI::Audio::Handle musicHandle{}; // 流している曲（自分で音量を下げて消す）
};

} // namespace Project_TD2_2
