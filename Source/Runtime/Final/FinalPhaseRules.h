#pragma once

#include "HIKARI/Project/WorldView.h"
#include "../Boss/BossFrame.h"
#include "FinalPhaseComponent.h"

namespace Project_TD2_2 {

// 第 3 段階の入りの演出の規則：2 本目の条が空になった tick に始め、次の tick に舞台を決めてボスとプレイヤーを置き、
// 演出の資産（Sequence）を流す。資産の時刻が時計：イベント区間 Final.<拍> が来た tick に、その拍の規則（見た目だけの弾・
// 落下・体を隠す・大蛇・筋斗雲）を 1 度だけ済ませる。Final.Settle（無ければ資産の終わり）でカメラを渡す段へ、渡し
// 終えたら済み（その後は追跡戦）。飛ばした時も、残りの拍の規則を同じ順に済ませるので、終わりの姿は同じになる。
// final が nullptr（部品が無い）・finalEnabled が偽の時は、これまでどおり撃破。
class FinalPhaseRules final {
public:
    static bool Enabled(const FinalPhase* final) { return final != nullptr && final->finalEnabled; }
    // 2 本目の条が空になった tick（BossHealthBars::CheckFinalEmptied の後）に呼ぶ：演出を始める頼みを立てる
    // （舞台と資産は次の Step で決める）。
    static void Begin(Boss& boss, FinalPhase& final);
    // 固定 tick（BossPhaseShiftRules::Step の後）：段を進め、拍の規則を済ませ、演出の間はプレイヤーを止める。
    static void Step(BossFrame& frame, HIKARI::ObjectView bossObject);
    // 演出の間（始めの頼みから、カメラを渡し終えるまで。島の上の戦いの間は、巻き付きの見せ方のカットの間だけ）。HUD は
    // プレイヤーの条を引っ込める。
    static bool Cinematic(const FinalPhase* final) {
        if (final == nullptr)
            return false;
        const FinalBeat beat = final->state.beat;
        if (beat == FinalBeat::Fight) {
            const FinalCoilShot shot = final->coilShow.shot;
            return shot != FinalCoilShot::None && shot != FinalCoilShot::Return;
        }
        return beat != FinalBeat::None && beat != FinalBeat::Done;
    }
    // プレイヤーの入力を止めて無敵にしておく間（渡しの段に入ったら返す。大蛇が逃げる間も止める）。
    static bool HoldsPlayer(const FinalPhase* final) {
        if (final == nullptr)
            return false;
        const FinalBeat beat = final->state.beat;
        return beat == FinalBeat::Begin || beat == FinalBeat::Show || beat == FinalBeat::Flee;
    }
    // 演出を飛ばせる間（演技の間と、入りの最後の、咆哮で吹き飛ばしてひょうたんが目覚めるまで）。
    static bool Skippable(const FinalPhase* final) {
        return final != nullptr &&
               (final->state.beat == FinalBeat::Begin || final->state.beat == FinalBeat::Show ||
                (final->state.beat == FinalBeat::Settle && final->state.blast && !final->state.skipped));
    }
    // 入りを一度飛ばして、咆哮の手前から流し直しているか（もう一度飛ばすと、戦いの始めへ進む）。
    static bool SkippedToRoar(const FinalPhase* final) {
        return final != nullptr && final->state.softSkipped && !final->state.outro;
    }
    // 島の上の戦いの間（プレイヤーは自由に動け、大蛇の頭をロックオンできる）。
    static bool Fighting(const FinalPhase* final) { return final != nullptr && final->state.beat == FinalBeat::Fight; }
    // 吹き飛ばす時の渡しの段の中で、ひょうたんの目覚めのカットが始まる秒（にらむカット＋吹き飛ぶカット）と、
    // その長さ（見せない時は 0）。
    static float AwakenStart(const FinalPhase& final) {
        return (final.finalBlastCutSeconds > 0.0f ? final.finalBlastCutSeconds : 0.0f) +
               (final.finalBlastShotSeconds > 0.0f ? final.finalBlastShotSeconds : 0.0f);
    }
    static float AwakenLength(const FinalPhase& final) {
        return final.state.blast && final.finalAwakenShot && final.finalAwakenShotSeconds > 0.0f
                   ? final.finalAwakenShotSeconds
                   : 0.0f;
    }
    // 吹き飛ばした後、最後のカットからゲームのカメラへ混ぜる秒（目覚めのカットがある時は、その後の秒）。
    static float BlastBlend(const FinalPhase& final) {
        const float blend = AwakenLength(final) > 0.0f ? final.finalAwakenBlendSeconds : final.finalBlastBlendSeconds;
        return blend > 0.0f ? blend : 0.0f;
    }
    // 渡し（演出のカメラからゲームのカメラへ混ぜる）の秒：島の上の戦いの入りは finalFightSettleSeconds、ほかは
    // finalSettleSeconds。
    static float SettleSeconds(const FinalPhase& final) {
        // 入りの最後の咆哮で吹き飛ばす時：にらむカットのまま → 吹き飛んだ先のカット → ゲームのカメラへ混ぜる、の合計。
        if (final.state.blast)
            return AwakenStart(final) + AwakenLength(final) + BlastBlend(final);
        return final.finalGroundFight && !final.state.fightMissing && !final.state.outro
                   ? final.finalFightSettleSeconds
                   : final.finalSettleSeconds;
    }
    // ボスの体の物体を舞台に止めておく間（舞台を決めた後ずっと。体は落ちて消えた後も戻らない）。
    static bool Pinned(const FinalPhase* final) {
        if (final == nullptr)
            return false;
        const FinalBeat beat = final->state.beat;
        return beat == FinalBeat::Show || beat == FinalBeat::Settle || beat == FinalBeat::Fight ||
               beat == FinalBeat::Flee || beat == FinalBeat::Done;
    }
    // 第 3 段階の勝ち：当たらないボスの HP をここで空にする（次の tick にボスが撃破になり、戦いの流れが勝ちにする）。
    // extra は記録の行に足す文字（追跡戦で追い付いた時と、締めの演出の終わりが使う）。
    static void Defeat(BossFrame& frame, HIKARI::ObjectView bossObject, const char* extra);
    // 止めておく間の、ボスの体の物体の変換（規則の時計の落下を含む）。
    static HIKARI::GameProjectTransform StageTransform(const Boss& boss, const FinalPhase& final);

    // 落下：資産の秒 seconds の時の、足元のずれ（舞台の空間 m）と、舞台の X 軸回りに後ろへ倒れた角度（ラジアン。正が
    // 後ろ＝頭が −Z へ）。Final.Tip より前は 0。Final.Gone の後は、その時の所で止める。
    struct Fall {
        HIKARI::GameProjectFloat3 offset{};
        float angle = 0.0f;
        bool active = false;
    };
    static Fall FallAt(const FinalPhase& final, float seconds);
    // 舞台の空間の点・向き（+Z が場の内）を世界へ。
    static HIKARI::GameProjectFloat3 StageToWorld(const FinalPhase& final, HIKARI::GameProjectFloat3 local);
    static HIKARI::GameProjectFloat3 StageDirection(const FinalPhase& final, HIKARI::GameProjectFloat3 local);

    // イベント区間の時刻（無ければ start が負）。
    static const FinalCueTime& Cue(const FinalPhase& final, FinalCue cue) {
        return final.state.cues[static_cast<size_t>(cue)];
    }
    // イベント区間の中の進み（0〜1。始まる前は 0、終わった後は 1。段が無ければ 0）。長さ 0 の段は始まったら 1。
    static float CueProgress(const FinalPhase& final, FinalCue cue, float seconds);
    // イベント区間が始まったか（段が無ければ false）。
    static bool CueStarted(const FinalPhase& final, FinalCue cue, float seconds);
    static const char* CueName(FinalCue cue);
    // 流している資産のイベント区間を、拍ごと・クリップの区間ごとに写す（流し始めた時）。
    static void ReadCues(HIKARI::WorldView& world, HIKARI::GameProjectSequencePlaybackHandle handle, FinalPhase& final);
    // seconds の時に流すクリップの区間：始まっている区間のうち一番遅く始まったもの。終わった後も次の区間までは
    // 最後の姿で持つ（holdLast が偽なら、区間の外は nullptr）。
    static const FinalClipCue* ClipAt(const FinalClipCues& clips, float seconds, bool holdLast);
    // 区間の中の進み（0〜1）。
    static float ClipProgress(const FinalClipCue& clip, float seconds);
    static const char* BeatName(FinalBeat beat);
};

} // namespace Project_TD2_2
