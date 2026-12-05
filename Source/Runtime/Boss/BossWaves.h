#pragma once

#include "BossFrame.h"

namespace Project_TD2_2 {

// 放った斬撃をどう飛ばすか（振った剣の弧から決めた値）。
struct BossSlashLaunch {
    HIKARI::GameProjectFloat3 from{};
    HIKARI::GameProjectFloat3 direction{0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectFloat3 across{1.0f, 0.0f, 0.0f};
    // 振った弧の長さ。放った直後はこの幅から判定サイズまで伸びる（弧と斬撃を地続きにする）。
    float startWidth = 0.0f;
    // 斬撃の大きさの倍率（表の判定サイズに掛ける。溜めの後の一刀は大きい）。
    float sizeScale = 1.0f;
    // 振っている剣がもう当たっていたら、飛ぶ斬撃は当たらない（同じ一撃）。
    bool noHit = false;
    int move = -1;
    int strike = 0;
};

// 霞の斬撃とナイフ：飛ばす・プレイヤーに当てる・通った跡に残り煙を置く。
class BossWaves final {
public:
    // 放った斬撃の id を返す（放てなければ 0）。
    static uint64_t SpawnSlash(BossFrame& frame, const BossSlashLaunch& launch);
    // 剣そのものが当たった：同じ一撃の、もう放ってある斬撃は当たらなくする。
    static void SpendWave(Boss& boss, uint64_t waveId);
    static void SpawnKnives(BossFrame& frame, int moveIndex, HIKARI::GameProjectFloat3 from,
                            HIKARI::GameProjectFloat3 aim);
    // 回し蹴りの霞の輪：ボスの足元から、表の判定サイズ（最大半径）まで斬撃速度で広がる。
    static void SpawnRing(BossFrame& frame, int moveIndex);
    // 輪を center（床の高さ）から広げる。値（判定サイズ・斬撃速度・威力・被弾）は技の一撃 strike のもの（炎爆の着弾）。
    // 放った輪の id を返す（放てなければ 0）。
    static uint64_t SpawnRing(BossFrame& frame, int moveIndex, int strike, HIKARI::GameProjectFloat3 center);
    // 飛ばす・当てる・吸い込みの扇に入ったものを吸わせる（DeliverCatch で渡し分に足す）。
    static void Step(BossFrame& frame);
    // 吸い取った斬撃・ナイフ 1 つを、ヒョウタンへの渡し分（boss.caught）へ足す：煙・数・火の刃なら火弾の知らせ。
    // 口へ入りきった tick に呼ぶ。
    static void DeliverCatch(Boss& boss, const BossWave& wave);
    // 口へ引き込み中の斬撃・ナイフが、入りきった時にヒョウタンへ入れる煙の合計（捕まえられる空きから先に引く）。
    static float GetPullingSmoke(const Boss& boss);
    // 刃や斬撃がプレイヤーの体の軸に触れたか（触れたら true）。
    static bool Touches(const BossFrame& frame, HIKARI::GameProjectFloat3 a, HIKARI::GameProjectFloat3 b,
                        float thickness);
    // プレイヤーに当てる。無敵なら *dodged を立てて（null なら知らせず）false。direction は攻撃が押す向き。
    // 一撃が当たるのは 1 回だけ：呼んだ側は、当たっても無敵で抜けられても、その一撃をもう当てない。
    // 斬りの当たり（刃・斬撃・ナイフ・輪）。火の付いた一撃（fire）が当たればプレイヤーが炎上する。
    static bool HitPlayer(BossFrame& frame, int damage, HIKARI::GameProjectFloat3 direction, bool blow, int move,
                          int strike, const char* source, bool fire, bool* dodged = nullptr);
    // 場の霧へ少しずつ入れる煙を置く（煙の単位）。waitFrames tick 待ってから、frames tick かけて出し切る。
    // orbitStep が 0 でなければ、出している間、orbitCenter の周りを 1 tick に orbitStep (rad) ずつ回る（弧の形に
    // 入る）。
    static void AddDeposit(Boss& boss, HIKARI::GameProjectFloat3 position, float smoke, float radius, int frames,
                           int waitFrames = 0, HIKARI::GameProjectFloat3 orbitCenter = {}, float orbitStep = 0.0f,
                           HIKARI::GameProjectFloat3 slide = {});
    // 爆発の枠へ 1 つ入れる。枠は輪で使い回し、埋まっていれば一番古いものを上書きする。
    // 爆発の跡に残す煙（blast.leavesFog）は、ここで置く（枠が上書きされても煙は残る）。
    static void AddBlast(Boss& boss, const BossBlast& blast);
    static void StepDeposits(Boss& boss);
    static void Clear(Boss& boss);
};

} // namespace Project_TD2_2
