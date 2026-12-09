#pragma once

#include "HIKARI/Game.h"
#include "../Flow/FlowComponent.h"
#include "FightEndSmoke.h"

namespace Project_TD2_2 {

// 決着の画面。負けた時は、画面の色が抜けて暗くなり、真ん中に淡い墨の横帯が開いて「無惨」が浮かぶ。勝った時は、
// カメラが止まり、黒い霧が画面の周りから渦を巻いて集まって「霧咲」の形になり、叩きつけの一撃（光・白黒の閃き・
// 衝撃の輪・揺れ・止め・振動）で字が決まる（霧の資産が無ければ、中ほどが明るみ、淡い金白の横帯が開いて字が浮かぶ）。やり直す少し前に
// 覆いの色へ沈め、やり直した後の場面は、同じ色から明けて始まる。字は絵で描く（エンジンの文字は使わない）。やり直しの
// 選び（RetryMenu）がある場面では、負け・勝ちとも字が出きった後に選びへ替わり（横帯と字が消える）、選ばれた時に覆う。
struct FightEndScreen : HIKARI::Component {
    HIKARI_COMPONENT(FightEndScreen, "決着の画面（負け・勝ち）")
    NOTE("画面は 1920 × 1080 の論理ピクセルで置きます（絵は 2 倍の大きさ）。いつやり直すかは戦いの流れ"
         "（Flow の loseRestartSeconds・winRestartSeconds）が決め、この画面はそれに合わせて覆いへ沈みます。"
         "負けた後にやり直しの選び（RetryMenu）がある場面では、retryMenuSeconds で選びが出て、選ばれた時に覆います。")

    FIELD(HIKARI::Texture, deathVignette, {}, "負け：画面の四隅を暗くする絵（画面いっぱい）", HIKARI::Group("負けの絵"))
    FIELD(HIKARI::Texture, deathBand, {}, "負け：淡い墨の横帯")
    FIELD(HIKARI::Texture, deathWord, {}, "負け：字（無惨）")
    FIELD(HIKARI::Texture, winLight, {}, "勝ち：画面の中ほどを明るくする絵（画面いっぱい）", HIKARI::Group("勝ちの絵"))
    FIELD(HIKARI::Texture, winBand, {}, "勝ち：淡い金白の横帯")
    FIELD(HIKARI::Texture, winWord, {}, "勝ち：字（霧咲）")
    FIELD(float, bandX, 0.0f, "横帯の左端 (px。負け・勝ちで同じ)", HIKARI::Range(-1920.0f, 1920.0f), HIKARI::Step(0.5f),
          HIKARI::Group("置き場所"))
    FIELD(float, bandY, 415.0f, "…上端 (px)", HIKARI::Range(-1080.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, bandWidth, 1920.0f, "…幅 (px)", HIKARI::Range(1.0f, 3840.0f), HIKARI::Step(0.5f))
    FIELD(float, bandHeight, 250.0f, "…高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, deathWordX, 784.0f, "負けの字の左端 (px)", HIKARI::Range(-1920.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, deathWordY, 451.5f, "…上端 (px)", HIKARI::Range(-1080.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, deathWordWidth, 408.0f, "…幅 (px)", HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, deathWordHeight, 205.5f, "…高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, winWordX, 550.5f, "勝ちの字の左端 (px)", HIKARI::Range(-1920.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, winWordY, 314.0f, "…上端 (px)", HIKARI::Range(-1080.0f, 1080.0f), HIKARI::Step(0.5f))
    FIELD(float, winWordWidth, 896.0f, "…幅 (px)", HIKARI::Range(1.0f, 1920.0f), HIKARI::Step(0.5f))
    FIELD(float, winWordHeight, 450.0f, "…高さ (px)", HIKARI::Range(1.0f, 1080.0f), HIKARI::Step(0.5f))

    FIELD(float, deathDesaturation, 0.85f, "負け：画面の色を抜く強さ（0〜1）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f), HIKARI::Group("負けの画面"))
    FIELD(float, deathDim, 0.45f, "負け：画面を暗くする強さ（0〜0.95）", HIKARI::Range(0.0f, 0.95f),
          HIKARI::Step(0.01f))
    FIELD(HIKARI::Color3, deathDimColor, (HIKARI::Color3{0.02f, 0.02f, 0.03f}), "負け：暗くする時に寄せる色")
    FIELD(float, deathBlur, 2.0f, "負け：画面のぼかし (px)", HIKARI::Range(0.0f, 24.0f), HIKARI::Step(0.5f))
    FIELD(float, deathGraySeconds, 1.4f, "負け：色が抜けて暗くなりきるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, deathBandDelay, 0.5f, "負け：横帯が開き始めるまで (秒。負けてから)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, deathBandSeconds, 0.9f, "負け：横帯が開ききるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, deathWordDelay, 0.9f, "負け：字が浮かび始めるまで (秒。負けてから)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, deathWordSeconds, 1.5f, "負け：字が浮かびきるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, deathWordStartScale, 1.08f, "負け：字の浮かび始めの大きさ（1 へ縮んで落ち着く）",
          HIKARI::Range(0.5f, 2.0f), HIKARI::Step(0.01f))
    FIELD(float, deathWordDrift, 0.012f, "負け：浮かんだ後も字がゆっくり大きくなる速さ（1 秒あたりの割合）",
          HIKARI::Range(0.0f, 0.2f), HIKARI::Step(0.001f))
    FIELD(HIKARI::Color3, deathCoverColor, (HIKARI::Color3{0.0f, 0.0f, 0.0f}), "負け：やり直す前に沈む覆いの色")
    FIELD(float, retryMenuSeconds, 3.0f,
          "負け：やり直しの選びがある場面で、選びを出すまで (秒。負けてから。出ると横帯と字が消えていく)",
          HIKARI::Range(0.0f, 30.0f), HIKARI::Step(0.05f))

    FIELD(float, winLightSeconds, 1.2f, "勝ち：中ほどが明るみきるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f), HIKARI::Group("勝ちの画面"))
    FIELD(float, winBandDelay, 0.4f, "勝ち：横帯が開き始めるまで (秒。勝ってから)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, winBandSeconds, 0.9f, "勝ち：横帯が開ききるまで (秒)", HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))
    FIELD(float, winWordDelay, 0.7f, "勝ち：字が浮かび始めるまで (秒。勝ってから)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.05f))
    FIELD(float, winWordSeconds, 1.4f, "勝ち：字が浮かびきるまで (秒)", HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))
    FIELD(float, winWordStartScale, 0.94f, "勝ち：字の浮かび始めの大きさ（1 へ広がって落ち着く）",
          HIKARI::Range(0.5f, 2.0f), HIKARI::Step(0.01f))
    FIELD(float, winWordDrift, 0.006f, "勝ち：浮かんだ後も字がゆっくり大きくなる速さ（1 秒あたりの割合）",
          HIKARI::Range(0.0f, 0.2f), HIKARI::Step(0.001f))
    FIELD(HIKARI::Color3, winCoverColor, (HIKARI::Color3{0.93f, 0.91f, 0.86f}), "勝ち：やり直す前に沈む覆いの色")
    FIELD(float, winMenuSeconds, 4.0f,
          "勝ち：やり直しの選びがある場面で、選び（タイム）を出すまで (秒。勝ってから。出ると字が消えていく)",
          HIKARI::Range(0.0f, 30.0f), HIKARI::Step(0.05f))

    FIELD(HIKARI::VfxAsset, winSmokeEffect, {},
          "勝ち：字の形に集まる霧の資産（WinWordSmoke。空なら霧を使わず、光と横帯で字を浮かべる）",
          HIKARI::Group("勝ちの字の霧"))
    FIELD(float, winSmokeStartSeconds, 0.6f, "霧の域を置くまで (秒。勝ってから。それまでにカメラが止まる)",
          HIKARI::Range(0.0f, 5.0f), HIKARI::Step(0.05f))
    FIELD(float, winLookUpDegrees, 20.0f,
          "勝った時、止まるまでにカメラを上へ向ける角度（度。霧の字の後ろを空にする。締めの演出の後も流れ続ける雲の"
          "前に字を置くと、雲と一緒に引き伸ばされる）",
          HIKARI::Range(0.0f, 60.0f), HIKARI::Step(1.0f))
    FIELD(float, winGatherSeconds, 1.4f, "霧が集まりきって叩きつけるまで (秒。域が動き出してから)",
          HIKARI::Range(0.2f, 5.0f), HIKARI::Step(0.05f))
    FIELD(float, winStreamStrength, 60.0f, "周りから飛び込む煙の筋 1 本の濃さ（1 秒あたり。0 で筋を出さない）",
          HIKARI::Range(0.0f, 2000.0f), HIKARI::Step(10.0f))
    FIELD(float, winStreamSpin, 0.35f, "筋が字へ飛び込むまでに回る量（回転数）", HIKARI::Range(0.0f, 2.0f),
          HIKARI::Step(0.05f))
    FIELD(float, winBlastSpeed, 8.0f, "叩きつけで、字の形の煙を外へはじき飛ばす強さ", HIKARI::Range(0.0f, 60.0f),
          HIKARI::Step(0.5f))
    FIELD(float, winFlash, 0.8f, "叩きつけの白い光の濃さ（0〜1。覆いの色で光る）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.05f))
    FIELD(HIKARI::PostProfile, winImpactProfile, {},
          "叩きつけの全画面の効果（BossImpactMono：白黒の閃きと、字から広がる衝撃の輪。輪の所に色ずれとぼかしが付く）")
    FIELD(int, winMonoFrames, 3, "…白黒の閃きの長さ (F。初めの半分は白黒を反転)", HIKARI::Range(0, 30))
    FIELD(float, winShock, 1.0f, "…衝撃の輪の強さ（0 で出さない）", HIKARI::Range(0.0f, 1.0f), HIKARI::Step(0.05f))
    FIELD(float, winShockSeconds, 0.7f, "…衝撃の輪が広がりきって消えるまで (秒)", HIKARI::Range(0.05f, 3.0f),
          HIKARI::Step(0.05f))
    FIELD(float, winShockRadius, 1.9f, "…衝撃の輪が広がりきった半径（画面の高さを 1）", HIKARI::Range(0.1f, 4.0f),
          HIKARI::Step(0.05f))
    FIELD(float, winShakeMeters, 0.3f, "叩きつけのカメラの揺れ幅 (m)", HIKARI::Range(0.0f, 2.0f), HIKARI::Step(0.01f))
    FIELD(float, winPunchDegrees, 5.0f, "叩きつけの瞬間に画角を狭める量 (度。揺れと一緒に戻る)",
          HIKARI::Range(0.0f, 20.0f), HIKARI::Step(0.5f))
    FIELD(float, winWordPopScale, 1.35f, "叩きつけで字の絵が現れる時の大きさ（1 へ縮んで決まる）",
          HIKARI::Range(1.0f, 3.0f), HIKARI::Step(0.01f))
    FIELD(float, winWordPopSeconds, 0.16f, "…1 へ縮みきるまで (秒)", HIKARI::Range(0.02f, 2.0f), HIKARI::Step(0.01f))
    FIELD(float, testWinSmokeAtSeconds, 0.0f,
          "確かめ用：0 より大きいと、場面が始まってこの秒で勝ちの霧と字を出す（勝ち負けは変えない。ふだんは 0）",
          HIKARI::Range(0.0f, 600.0f), HIKARI::Step(0.5f), HIKARI::Group("確かめ用"))
    FIELD(int, traceEveryFrames, 0,
          "勝ちの霧の間、カメラ（描いた姿勢・出した姿勢）をこの F ごとにログへ出す（0 で出さない）",
          HIKARI::Range(0, 600))

    FIELD(float, bandStartHeight, 0.3f, "横帯の開き始めの高さ（開ききった高さに対する割合）", HIKARI::Range(0.0f, 1.0f),
          HIKARI::Step(0.01f), HIKARI::Group("覆い"))
    FIELD(float, coverSeconds, 0.9f, "やり直す前に覆いへ沈みきるまで (秒。やり直す時刻に沈みきる)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))
    FIELD(float, uncoverSeconds, 0.9f, "やり直した後の場面が、覆いの色から明けきるまで (秒)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.05f))

    // 動いている間の状態（保存しない）。前のフレームの段階と、負け・勝ちに入ってからの実時間の秒。
    FlowPhase phaseBefore = FlowPhase::Waiting;
    float endSeconds = 0.0f;
    // やり直した後の明け：覆いの色（0 なし、1 負け、2 勝ち、3 タイトルの「ボス戦から」）、その色、明け始めてからの秒。
    int uncover = 0;
    HIKARI::Color3 uncoverColor{};
    float uncoverTime = 0.0f;
    bool uncoverRead = false;
    // 勝ちの字の霧（カメラ・域・叩きつけ）。確かめ用の時計。
    FightEndSmokeState smoke{};
    float testClock = 0.0f;
};

} // namespace Project_TD2_2
