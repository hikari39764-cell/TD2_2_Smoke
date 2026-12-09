#pragma once

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// 戦場の背景音。場面の始めから空島の曲を流し（開幕の演出がある時は、演出の資産のイベント区間「Music」（着地の後）か、演出が
// 済んだ・飛ばした所から無音で上げる）、戦いが始まったらゲーム全体の値（Params）の Fight.State（戦いの段階）と
// Fight.Stage（ボスの段）を読んで段の曲へ替える。段が変わってその段の演出（登場・変わり目・第 3 段階の入り）が始まっても
// 前の曲を流し続け、演出の資産のイベント区間「Music」に来た所で次の曲へ重ねて入れ替える（showKeepsMusic を切ると、演出の
// 始めに前の曲を消して無音で待つ）。演出にイベント区間「MusicOut」があれば、そこから前の曲をゆっくり消し（区間の長さで
// 消えきる）、次の曲は「Music」で無音から上げる。演出が無い・飛ばした時は、演出が終わった所で入れ替える。勝ち・負けで
// 消す。戦いの流れ（Flow）やボスには触らない。
// 戦場の場面に 1 つ置く（どの物体に付けてもよい）。
struct BattleMusic : HIKARI::Component {
    HIKARI_COMPONENT(BattleMusic, "戦いの曲")
    NOTE("場面の始めに空島の曲が上がり、戦いが始まるまで流れます（タイトルのはじめるから開幕の演出が"
         "流れる時は、開幕の演出の資産のイベント区間「Music」（着地の後）から上がります。演出を飛ばした時は"
         "飛ばした所から。ボス戦からは場面の始めから）。段の演出（登場・変わり目・第 3 段階の入り）の間も前の曲が"
         "流れ続け、演出の資産のイベント区間「Music」に来た所で、前の曲が消えながら次の曲が上がります（登場：刀へ手を"
         "伸ばす所、変わり目：太陽を握りつぶす少し前、第 3 段階の入り：黒い煙が噴き上がる所）。入れ替わる時刻は、演出の"
         "作業場で「Music」の区間を動かして変えます（聞かせたい所より少し前に置く）。演出に「MusicOut」の区間が"
         "あれば、その始めから前の曲がゆっくり消え、区間の終わりで消えきります（変わり目：ボスが崩れ落ちる所、"
         "第 3 段階の入り：ボスが崖から落ちきった所）。区間は「Music」より前で終わるように置きます。演出が無い・"
         "飛ばした時は、演出が終わった所で入れ替わります。曲は繰り返します。空の段は、前の曲を流し続けます。段の曲は場面の"
         "始めに読み込んでおきます（流す時に画が止まらないように）。音量は設定画面の音量（全体）が効きます。")
    FIELD(HIKARI::Sound, islandMusic, {},
          "空島の曲（場面の始め・開幕の演出の「Music」から、戦いの最初の演出まで。空なら流さない）", HIKARI::Group("曲"))
    FIELD(HIKARI::Sound, stageOneMusic, {}, "第一形態の曲（空なら空島の曲のまま）")
    FIELD(HIKARI::Sound, stageTwoMusic, {}, "第二形態の曲（空なら第一形態の曲のまま）")
    FIELD(HIKARI::Sound, stageThreeMusic, {}, "第三形態（大蛇）の曲（空なら前の曲のまま）")
    FIELD(float, islandFadeSeconds, 3.0f, "空島の曲が無音から上がりきるまで (秒。場面の始め・開幕の演出の「Music」から)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f), HIKARI::Group("移り方"))
    FIELD(bool, showKeepsMusic, true,
          "段の演出の間も前の曲を流し続ける（演出の「Music」で次の曲へ入れ替える。切ると、演出の始めに前の曲を消して、"
          "無音から次の曲を上げる）")
    FIELD(float, musicOutSeconds, 3.8f,
          "…切った時：段の演出が始まってから、前の曲が消えきるまで (秒。演出の「MusicOut」の区間が 0.2 秒より"
          "短い時も、この長さで消す)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, musicInSeconds, 2.0f,
          "演出の「Music」から、次の曲が上がりきるまで (秒。前の曲が流れていれば、同じ長さで消えながら入れ替わる)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, crossFadeSeconds, 3.0f, "演出が無い・飛ばした時に、前の曲と次の曲が入れ替わる長さ (秒)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, winFadeSeconds, 3.0f, "勝った時、曲が消えるまで (秒)", HIKARI::Range(0.0f, 20.0f), HIKARI::Step(0.1f))
    FIELD(float, loseFadeSeconds, 2.0f, "負けた時、曲が消えるまで (秒)", HIKARI::Range(0.0f, 20.0f), HIKARI::Step(0.1f))
    FIELD(float, leaveFadeSeconds, 0.5f, "場面を離れた時（やり直し・ほかの場面へ）、曲が消えるまで (秒)",
          HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))

    void OnStart() override;
    void Update(float dt) override;
    void OnDestroy() override;

    // 動いている間の状態（保存しない）。
    bool islandPlaying = false; // 空島の曲が鳴っている
    bool islandWaiting = false; // 空島の曲を上げるのを待っている（開幕の演出の「Music」か、演出が無い・済んだ所で上げる）
    bool islandCued = false;    // 開幕の演出の「Music」が来た
    int playingStage = 0;       // いま曲が鳴っている段（0 は段の曲が鳴っていない）
    int pendingStage = 0;       // 曲を入れ替える合図を待っている段（0 は待っていない）
    float waitSeconds = 0.0f;   // 待ち始めてからの実時間 (秒)
    bool sawCinematic = false;  // 待っている間に演出が始まった
    bool fadedOut = false;      // 待っている間に、演出が始まったので前の曲を消した（showKeepsMusic を切った時だけ）
    bool cueRequested = false;  // 演出の「Music」が来た
    float outSeconds = -1.0f;   // 演出の「MusicOut」が頼んだ、前の曲が消えきるまでの長さ (秒。負は頼まれていない)
    // 場面の始めに残っていた Fight.State（前の場面の値。-1 は無し）と、この場面の流れが値を出したか。出すまでは、前の
    // 場面の勝ち負け・戦いの値を読まない。
    int staleState = -1;
    bool fightSeen = false;
    float busySeconds = 0.0f;   // 最後に頼んだ入れ替わり・消える・上がるが終わるまでの実時間 (秒)
    bool ended = false;         // 勝ち・負けで曲を消した（この場面ではもう流さない）
    // 鳴っている曲（PlayMusic が返した手綱）と、自分で音量を下げて消している曲・その長さと経った実時間 (秒。長さ 0 は
    // 消していない)。
    HIKARI::Audio::Handle musicHandle{};
    HIKARI::Audio::Handle fadingHandle{};
    float fadeTotal = 0.0f;
    float fadeElapsed = 0.0f;
};

// 演出（登場・変わり目・第 3 段階の入り）が、演出の資産のイベント区間「Music」に来た時に呼ぶ。待っている段の曲を上げる。
void CueBattleMusic();
// 開幕の演出が、演出の資産のイベント区間「Music」（着地の後）に来た時に呼ぶ。待っている空島の曲を上げる。
void CueIslandMusic();
// 演出が、演出の資産のイベント区間「MusicOut」に来た時に呼ぶ。鳴っている曲を seconds 秒（区間の長さ）でゆっくり消す。
void FadeOutBattleMusic(float seconds);
// 一時停止の画面から場面を離れる（やり直す・タイトルに戻る）時に呼ぶ。鳴っている曲を seconds 秒で消し、この場面では
// もう流さない（場面が替わるとエンジンが音を全部止めるので、その前に消しきる）。
void LeaveBattleMusic(float seconds);

} // namespace Project_TD2_2
