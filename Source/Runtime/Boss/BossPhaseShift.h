#pragma once

#include "HIKARI/Project/WorldView.h"
#include "BossComponent.h"
#include "BossPhaseShiftComponent.h"

namespace Project_TD2_2 {

// フェーズの変わり目の演出の規則：1 本目が空になった tick に始め、次の tick に舞台を決めて演出の資産（Sequence）
// を流す。資産の時刻が時計：一閃のイベント区間でフェーズ 2 の見た目へ切り替えて HP の条を満たし始め、
// Settle のイベント区間（無ければ資産の終わり）でカメラをゲームのカメラへ渡す段へ、渡し終えたら済み。
// 変わり目そのもの（無敵・技を出さない・2 本目を満たす）は BossHealthBars が受け持つ。見た目は BossPhaseShiftVisuals、
// カメラの渡しは BossPhaseShiftCamera。設定と状態は同じ物体の BossPhaseShift。shift が nullptr（部品が無い）の時は、
// 演出を切った時と同じ（変わり目は Boss.phaseShiftFrames の間、待機のまま）。
class BossPhaseShiftRules final {
public:
    // 変わり目の長さの上限 (F)：演出をする時はクリップの長さ（shiftClipSeconds ÷ 流す速さ）＋渡し＋余り（済んだ時に
    // 打ち切る）、しない時は phaseShiftFrames。
    static int TotalFrames(const Boss& boss, const BossPhaseShift* shift);
    // 1 本目が空になった tick（BossHealthBars::CheckEmptied の後）に呼ぶ：演出を始める頼みを立てる（資産は次の Step で
    // 流す）。rootBefore は打ち切る前の体の高さ（記録に書く）。
    static void Begin(Boss& boss, BossPhaseShift* shift, HIKARI::GameProjectFloat3 playerCenter, bool hasPlayer,
                      float rootBefore);
    // 固定 tick の始め（BossHealthBars::Step の後）：段を進める。演出の後の、技を選ばない間も数える。
    static void Step(HIKARI::WorldView& world, Boss& boss, BossPhaseShift* shift);
    // 演出の間（始めの頼みから、カメラを渡し終えるまで）：プレイヤーの入力を止めて無敵にする。
    static bool Cinematic(const BossPhaseShift* shift) {
        if (shift == nullptr)
            return false;
        const BossShiftBeat beat = shift->state.beat;
        return beat != BossShiftBeat::None && beat != BossShiftBeat::Done;
    }
    // 第二形態の名前を出すか（演技の間、名前の拍「Shift.Name」に入ってから。演技が済む・飛ばすと下ろす）。
    static bool NameShown(const BossPhaseShift* shift) {
        return shift != nullptr && shift->state.beat == BossShiftBeat::Show && !shift->state.skipped &&
               CueStarted(*shift, BossShiftCue::Name, shift->state.ruleSeconds);
    }
    // 体の物体を舞台に止めておく間（資産のカメラは骨格の体の物体に付くので、浮遊のゆれを入れない）。
    static bool Pinned(const BossPhaseShift* shift) {
        return shift != nullptr &&
               (shift->state.beat == BossShiftBeat::Show || shift->state.beat == BossShiftBeat::Settle);
    }
    // 止めておく間の、体の物体の変換。
    static HIKARI::GameProjectTransform StageTransform(const Boss& boss, const BossPhaseShift& shift);
    // 演出の後の、技を選ばない間。
    static bool Calm(const BossPhaseShift* shift) { return shift != nullptr && shift->state.calmLeft > 0; }
    // プレイヤーを置き直す頼み（舞台を決めた tick に立つ）を取る。取ったら true（at：置く所、facing：向く向き）。
    static bool TakePlacement(BossPhaseShift* shift, HIKARI::GameProjectFloat3& at, HIKARI::GameProjectFloat3& facing);
    // プレイヤーを置く所の地面と、プレイヤーのコライダーの半分の高さ。物体の位置はコライダーの中心なので、地面に
    // shiftPlayerLift だけを足して置くと、半分の高さの分だけ地面に埋まる。
    // 地面：at の x・z の上から下向きのレイを撃つ（プレイヤー自身は無視）。当たらなければ fallbackGround（ボスの
    // 足元）。
    // 半分の高さ：プレイヤーの今の位置の上から下向きのレイを撃ち、プレイヤーのコライダーの頂点に当たれば、その高さと
    // 物体の位置の差（場面のコライダーの大きさを二重に持たない）。読めなければ場面の Player の値に合わせた既定値。
    struct PlayerStand {
        float ground = 0.0f;
        float halfHeight = 0.0f;
        bool groundFound = false;
        bool halfHeightRead = false;
    };
    static PlayerStand MeasurePlayerStand(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle player,
                                          HIKARI::GameProjectFloat3 at, float fallbackGround);
    // 置いた次の tick に足が地面より下に埋まっていないかを 1 度だけ見る頼みを立てる／取る（取ったら true）。
    static void NotePlaced(BossPhaseShift* shift) {
        if (shift != nullptr)
            shift->state.placeCheckPending = true;
    }
    static bool TakePlaceCheck(BossPhaseShift* shift) {
        if (shift == nullptr || !shift->state.placeCheckPending)
            return false;
        shift->state.placeCheckPending = false;
        return true;
    }
    // イベント区間の時刻（無ければ start が負）。
    static const BossShiftCueTime& Cue(const BossPhaseShift& shift, BossShiftCue cue) {
        return shift.state.cues[static_cast<size_t>(cue)];
    }
    // イベント区間の中の進み（0〜1。始まる前は 0、終わった後は 1。段が無ければ 0）。長さ 0 の段は始まったら 1。
    static float CueProgress(const BossPhaseShift& shift, BossShiftCue cue, float seconds);
    // イベント区間が始まったか（段が無ければ false）。
    static bool CueStarted(const BossPhaseShift& shift, BossShiftCue cue, float seconds);
    // 流している資産のイベント区間を、拍ごとに写す（流し始めた時・プレビューの手綱が変わった時）。
    static void ReadCues(HIKARI::WorldView& world, HIKARI::GameProjectSequencePlaybackHandle handle,
                         BossPhaseShift& shift);
};

} // namespace Project_TD2_2
