#pragma once

#include <array>
#include <string>

#include "HIKARI/Game.h"
#include "../Ranking/RankingBoard.h"

namespace Project_TD2_2 {

// 負けた後・勝った後に選べるやり直し方。
enum class RetryChoice { None, Title, Retry, Boss, StageTwo, StageThree };

// 負けた後の、やり直す所の選び。戦いの流れ（Flow）が負けて画面が暗くなりきった時に出し、選ばれた所から始める
// （場面の読み直しと Play の覚え書きは FlowSystem が行う）。同じ物体の「スプライトフォント」で描く。
// 負けた時は見出しを出さず、項目だけを並べる。
//   ボス戦の前に負けた時：タイトルに戻る・やり直す・ボス戦から
//   ボス戦で負けた時：タイトルに戻る・ボス戦から（第二形態以降なら第二形態から、第三形態なら第三形態からも）
//   ボスを倒した時（決着の画面の霧の字が決まった後）：クリアのタイムと、タイトルに戻る・ボス戦から。同じ物体に
//   「ランキングの表」があれば、タイムが上位 10 件に入った時は先に名前を入れてもらい、その後に順位表を出す
//   （入らなければすぐ順位表）
// この部品が場面に無い時は、これまでどおり決まった秒の後にやり直す。
struct RetryMenu : HIKARI::Component {
    HIKARI_COMPONENT(RetryMenu, "やり直しの選び")
    NOTE(
        "負け・勝ちの決着の画面の字が出きると（決着の画面の retryMenuSeconds・winMenuSeconds）出ます。同じ物体の「スプライトフォント」で"
        "描くので、文を変えて新しい字が要る時は、その字の絵（Tools/SpriteFont/HudFont.chars.txt）を作り直して"
        "ください。画面は 1920 × 1080 の論理ピクセルで置きます。")
    FIELD(HIKARI::SceneAsset, titleScene, {}, "タイトルに戻るで移る場面", HIKARI::Group("つなぎ"))
    FIELD(std::string, titleText, "タイトルに戻る", "タイトルに戻る項目の名前", HIKARI::Group("文"))
    FIELD(std::string, retryText, "やり直す",
          "やり直す項目の名前（ボス戦の前に負けた時だけ出す。いまの場面を読み直す）")
    FIELD(std::string, bossText, "ボス戦から", "ボス戦から項目の名前（ボスの島の入口から）")
    FIELD(std::string, stageTwoText, "第二形態から", "第二形態から項目の名前（第二形態以降で負けた時だけ出す）")
    FIELD(std::string, stageThreeText, "第三形態から",
          "第三形態から項目の名前（第三形態で負けた時だけ出す。雲に乗って大蛇を追う所から）")

    FIELD(float, headingSize, 64.0f, "勝った時の見出しの字の大きさ (px)", HIKARI::Range(8.0f, 200.0f),
          HIKARI::Step(1.0f), HIKARI::Group("配置"))
    FIELD(float, textSize, 40.0f, "項目の字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, centerX, 960.0f, "見出しと項目の横の真ん中 (px)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, rowCenterY, 540.0f, "負けた時の項目の並び全体の縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, rowGap, 96.0f, "項目と項目の間 (px)", HIKARI::Range(0.0f, 500.0f), HIKARI::Step(1.0f))
    FIELD(float, rowWidth, 560.0f, "項目の押せる幅 (px。真ん中から左右へ半分ずつ)", HIKARI::Range(10.0f, 1920.0f),
          HIKARI::Step(1.0f))
    FIELD(float, markGap, 36.0f, "選んでいる印（字の左の縦の棒）と字の間 (px)", HIKARI::Range(0.0f, 200.0f),
          HIKARI::Step(1.0f))
    FIELD(float, appearSeconds, 0.4f, "出てから見えきるまで (秒)", HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.05f))

    FIELD(HIKARI::Color, shadeColor, (HIKARI::Color{0.02f, 0.02f, 0.025f, 0.6f}),
          "後ろにかける暗さ（負けの画面の色の上に重ねる）", HIKARI::Group("色"))
    FIELD(HIKARI::Color, textColor, (HIKARI::Color{0.62f, 0.604f, 0.561f, 1.0f}), "選んでいない字の色")
    FIELD(HIKARI::Color, selectedColor, (HIKARI::Color{0.961f, 0.933f, 0.863f, 1.0f}), "選んでいる字の色")
    FIELD(HIKARI::Color, markColor, (HIKARI::Color{0.788f, 0.655f, 0.486f, 1.0f}), "選んでいる印の色")

    FIELD(std::string, winHeadingText, "霧咲", "勝った時の見出し", HIKARI::Group("勝ち"))
    FIELD(std::string, timeLabelText, "タイム", "タイムの前に付ける名前")
    FIELD(float, labelGap, 40.0f, "名前とタイムの間 (px)", HIKARI::Range(0.0f, 300.0f), HIKARI::Step(1.0f))
    FIELD(float, winHeadingY, 110.0f, "勝った時の見出しの縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, winTimeY, 200.0f, "タイムの縦の真ん中 (px)", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, winTimeSize, 56.0f, "タイムの字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, winRowTopY, 930.0f, "勝った時の一つ目の項目の縦の真ん中 (px。順位表の下)",
          HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, winRowGap, 72.0f, "勝った時の項目と項目の間 (px)", HIKARI::Range(0.0f, 500.0f), HIKARI::Step(1.0f))
    FIELD(HIKARI::Color, winShadeColor, (HIKARI::Color{0.02f, 0.02f, 0.025f, 0.86f}),
          "勝った時に後ろにかける暗さ（勝ちの画面の明るい色の上に重ねる）")
    FIELD(HIKARI::Color, winHeadingColor, (HIKARI::Color{0.886f, 0.741f, 0.427f, 1.0f}), "勝った時の見出しの色")
    FIELD(HIKARI::Color, timeColor, (HIKARI::Color{0.961f, 0.933f, 0.863f, 1.0f}), "タイムの色")

    void OnStart() override;
    void OnDestroy() override;

    // 動いている間の状態（保存しない）。
    bool shown = false;
    bool won = false;
    float clearSeconds = 0.0f; // 勝った時のタイム（秒）。
    std::array<RetryChoice, 4> options{};
    int count = 0;
    int selected = 0;
    bool navigateHeld = false;
    float shownSeconds = 0.0f;
    RetryChoice chosen = RetryChoice::None;
    // 勝った時：名前を入れている間か（入れ終わると順位表と選び）、名前の入力、順位表、明るくする行（-1 で無し）。
    bool enteringName = false;
    NameEntry::State nameEntry;
    std::vector<RankingEntry> ranking;
    int rankingHighlight = -1;
};

namespace RetryMenuRules {
// 場面にやり直しの選びがあるか（無ければ Flow はこれまでどおり決まった秒の後にやり直す）。
bool Present();
// 選びを出す（もう出ていれば何もしない）。beforeBoss はボス戦の前に負けた、stage は負けた時のボスの段。
void Offer(bool beforeBoss, int stage);
// 勝った時の選びを出す（もう出ていれば何もしない）。seconds はクリアのタイム。
void OfferWin(float seconds);
// 選ばれたやり直し方を 1 度だけ返す（まだなら None）。
RetryChoice Take();
// 出ているか（出ている間は設定画面を開かない）。
bool Shown();
// タイトルに戻るで移る場面（空なら nullptr）。
const HIKARI::SceneAsset* TitleScene();
} // namespace RetryMenuRules

namespace RetryMenuSystem {
// 毎フレーム、ほかの画面の字より後に呼ぶ：操作・描く。
void LateUpdate(float dt);
} // namespace RetryMenuSystem

} // namespace Project_TD2_2
