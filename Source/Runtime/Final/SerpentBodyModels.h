#pragma once

#include "HIKARI/Project/WorldView.h"
#include "SerpentLookComponent.h"
#include "SerpentSpinePath.h"
#include "SerpentTypes.h"

namespace Project_TD2_2 {

// 大蛇の中の実体：頭（目も入っている）・体・尾のモデルを、背骨に沿って並べる。煙は風で流れても、この実体が形を保つ。
// モデルは場面に置かず、フレームごとにエンジンへ出し直す（出さなかったフレームには消える）。
// モデルは曲げられないので、体は一節の前半・後半を交互に、尾は 4 つに分けた部品を、道筋に沿って並べる。どのモデルも
// 「体の半幅 = 1」の同じ倍率で書き出してあり、同じ倍率で出すと、頭・体・尾の継ぎ目が元の模型のまま合う。
// 煙の形（煙の頭の基準の大きさ・煙の芯の太さ）は、モデルの大きさとは別に決める：モデルを替えても、煙は変わらない。
class SerpentBodyModels final {
public:
    // 頭のモデルの目の位置（頭の中心から、前・上・左右。m）。
    struct EyePlace {
        float forward = 0.0f;
        float up = 0.0f;
        float side = 0.0f;
    };
    static EyePlace Eye(const SerpentLook& look, float radius);
    // 頭のモデルを置く所：位置・向き・大きさ（モデルの 1 単位の長さ m）。頭の煙のエフェクトも、ここへ置く。
    static HIKARI::GameProjectTransform HeadTransform(const SerpentState& serpent, const SerpentLook& look,
                                                      float radius);
    // 体のモデルの、背の突起や肋の盛り上がりが届く所（煙の芯の半径に対する倍率）。煙の管は、谷をこれより内へ削らない。
    static float BodyReach(const SerpentLook& look);

    // 煙の芯の半径 (m)：頭から arc (m) 後ろ。radius は煙の体の半径、length は体の長さ（どちらも m）。
    // 体を包む煙の管と流体の煙（SerpentFluid）は、これに倍率を掛けた所に煙を置く。
    static float BodyRadius(const SerpentLook& look, float radius, float length, float arc);
    // 煙の頭の基準の大きさ (m)。頭を包む煙の管と流体の煙の、位置と太さの単位。
    static float HeadScale(const SerpentLook& look, float radius);
    // 頭の中心から、煙の頭の後ろの端までの長さ (m)。体を包む煙の管・流体の煙は、ここから後ろに置く。
    static float HeadBack(const SerpentLook& look, float radius);
    // 頭の上の向き（長さ 1。頭の前の向きに直角）。
    static HIKARI::GameProjectFloat3 HeadUp(const SerpentState& serpent, const SerpentLook& look);
    // tangent（長さ 1）に直角な、背の向き（長さ 1）。previous は、1 つ頭側の所の背の向き（体が真上・真下を向く所で使う）。
    static HIKARI::GameProjectFloat3 Dorsal(HIKARI::GameProjectFloat3 previous, HIKARI::GameProjectFloat3 tangent);
    // 吠えている強さ（0〜1。吠え始めてから coreRoarSeconds の間）。
    static float Roar(const SerpentState& serpent, const SerpentLook& look);

    // 胴と尾の煙の源（一節ぶん。SerpentBodyChunk）を置く所：位置・向き・大きさ（モデルの 1 単位の長さ m）。
    struct SmokePiece {
        HIKARI::GameProjectTransform transform{};
    };
    // 頭の煙の形（頭のモデルの輪郭）のすぐ後ろから尾の先まで、節を並べる。path は頭の中心から尾への背骨、length は体の長さ
    // (m)。尾は、体の長さの終わりへ向かって細くする。limit 個で足りない長さの体は、尾を前へ寄せる。置いた数を返す。
    // end には、節が並び終わる所（頭の中心からの長さ m）を入れる。
    static int SmokePieces(const SerpentState& serpent, const SerpentLook& look, float radius,
                           const SerpentSpinePath& path, float length, int limit, SmokePiece* out, float& end);

    // フレームに 1 度（SerpentLookLate から）。owner は出し物の持ち主（見た目の部品の物体）。serpent は描く状態
    // （無ければ nullptr）。体を皮のあるモデルで出す設定（coreSolidBody）の時だけ、モデルを出す。
    static void Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, const SerpentState* serpent,
                     SerpentLook& look);
};

} // namespace Project_TD2_2
