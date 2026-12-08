#include "SerpentBodyModels.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "HIKARI/Project/PresentationTypes.h"
#include "HIKARI/Project/PresentationViews.h"
#include "../Common/VectorMath.h"
#include "SerpentSpinePath.h"

namespace Project_TD2_2 {
namespace {

using namespace VectorMath;

// 出し物の番号（同じ番号は、前のフレームの物を置き換える）。
constexpr uint64_t kHeadId = 1u;
constexpr uint64_t kTailBase = 8u;
constexpr uint64_t kBodyBase = 16u;
// 体の部品（一節の半分）の数の上限。足りない時は、尾を前へ寄せる（体が短くなる。その先は煙だけ）。
constexpr int kBodyLimit = 80;
// モデルの寸法。どのモデルも「体の半幅 = 1」の同じ倍率。モデルを書き出す道具（export_game.py）が出す寸法
// （serpent_dims.json）と合わせる：頭の原点から体が始まる面までの長さ、頭の原点から目までの前・上・横、体の出っ張りが
// 届く所、体の部品（一節の半分）の長さ、尾の部品の数と 1 つの長さ。目の位置は、頭の煙のエフェクト（SerpentHeadSmoke）の
// 目の源（Eye Left・Eye Right）の置き場所にも同じ寸法が入っている。
constexpr float kHeadBack = 1.0f;
constexpr float kEyeForward = 1.0175f;
constexpr float kEyeUp = 0.3298f;
constexpr float kEyeSide = 0.7312f;
constexpr float kBodyReach = 1.05f;
constexpr float kBodyPieceLength = 1.32924f;
constexpr int kTailPieces = 4;
constexpr float kTailPieceLength = 1.94798f;
constexpr float kTailLength = kTailPieceLength * static_cast<float>(kTailPieces);
// 体が短すぎて尾が入りきらない時の、尾の大きさの下限（体と同じ倍率に対して）。
constexpr float kTailMinScale = 0.1f;
// モデルの「前」は局所の +Z。エンジンが読み込む時に前後が入れ替わるなら −1。
constexpr float kModelFront = 1.0f;
// 吠えた時：強さが上がりきるまでの秒と、coreRoarSeconds の後で消えるまでの秒。
constexpr float kRoarOpen = 0.14f;
constexpr float kRoarClose = 0.7f;
// 煙の形の基準（モデルの寸法とは別。前の作りの値のまま）：煙の頭の基準の大きさを 1 として、頭の中心から煙の頭の後ろの
// 端までの長さ。尾の先の煙の芯の太さ（煙の芯の太さに対する倍率）。
constexpr float kSmokeHeadBack = 1.1f;
constexpr float kSmokeTailTip = 0.1f;
// 頭の煙のエフェクト（SerpentHeadSmoke）は、頭の形を、頭のモデルを置く所からこれだけずらして置く（モデルの 1 単位に
// 対する割合。上・前）。煙の頭の目も、同じだけずれる。
constexpr float kSmokeHeadUp = -0.1f;
constexpr float kSmokeHeadForward = 0.6f;
// 煙の頭の目（右目。モデルの 1 単位）：位置（横・上・前。頭を包む煙は、頭の形 SerpentHeadShape の面の外へ 1 m ほど
// 広がるので、形の面の上に置いた目は煙に埋もれて見えない。煙の見た目の面に置く）、長い方の向き（鼻先に近い内・下
// から、後ろの外・上へつり上がる）、外へ開く向き（外・上・前）。見える目は、資産 SerpentHeadSmoke の燃える目（Eye の
// 源。斜めの細長い熱い煙。道具 head_eyes_asset.py の inner・outer の真ん中と向き）で、ここの値はそれに合わせる：
// 煙の管の描画が描く目の光は、流体の煙より先に描かれるので、燃える目の煙が薄い時にだけ奥に見える。
constexpr float kSmokeEyeSide = 0.95f;
constexpr float kSmokeEyeUp = 0.6f;
constexpr float kSmokeEyeForward = 1.4f;
constexpr Vec3 kSmokeEyeAxis{0.8f, 0.5f, -1.0f};
constexpr Vec3 kSmokeEyeFacing{0.6f, 0.65f, 0.45f};
// 胴と尾の煙の源：頭の後ろの端へ重ねる長さ（一節の長さに対する割合）と、尾が細くなる曲がり方。
constexpr float kSmokeHeadOverlap = 0.3f;
constexpr float kSmokeTaperPower = 0.65f;

// 局所の前・上を forward・up へ向ける回転（どちらも長さ 1 で直角）。
Quat Facing(Vec3 forward, Vec3 up) {
    const Vec3 right = Cross(up, forward);
    return RotationFromAxes(Scale(right, kModelFront), up, Scale(forward, kModelFront));
}

// up から forward の成分を除いて長さ 1 にする。forward と重なっている時は fallback から作る。
Vec3 Upright(Vec3 up, Vec3 forward, Vec3 fallback) {
    Vec3 value = Difference(up, Scale(forward, Dot(up, forward)));
    if (Length(value) < 0.05f)
        value = Difference(fallback, Scale(forward, Dot(fallback, forward)));
    if (Length(value) < 0.05f)
        value = Cross(forward, std::fabs(forward.x) < 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f});
    return Normalize(value, Vec3{0.0f, 1.0f, 0.0f});
}

// モデルの 1 単位の長さ (m)：体・尾と、頭。
float Unit(const SerpentLook& look, float radius) { return std::max(radius * look.coreModelScale, 0.01f); }
float HeadUnit(const SerpentLook& look, float radius) {
    return Unit(look, radius) * std::max(look.coreModelHeadScale, 0.05f);
}

// 頭のモデルの原点を、頭の中心から前へ出す距離 (m)。
float HeadShift(const SerpentLook& look, float radius) { return radius * look.coreModelForward; }

// 頭の中心から、体のモデルが始まる所までの長さ (m)。負なら、頭の中心より前から始まる。
float BodyStart(const SerpentLook& look, float radius) {
    return kHeadBack * HeadUnit(look, radius) - HeadShift(look, radius);
}

// 尾の置き方：尾が始まる所（頭の中心からの長さ m）と、尾のモデルの 1 単位の長さ (m)。体が尾より短い時は、尾を小さくする。
struct TailPlace {
    float start = 0.0f;
    float unit = 0.0f;
};

TailPlace PlaceTail(const SerpentLook& look, float radius, float length) {
    const float unit = Unit(look, radius);
    const float first = BodyStart(look, radius);
    const float room = std::max(length - first, 0.0f);
    const float full = kTailLength * unit;
    TailPlace tail;
    tail.unit = unit * std::clamp(room / full, kTailMinScale, 1.0f);
    tail.start = std::max(length - kTailLength * tail.unit, first);
    return tail;
}

struct Sender {
    HIKARI::PresentationModelView models;
    uint64_t owner = 0u;

    void Send(uint64_t id, const HIKARI::Model& model, Vec3 position, Quat rotation, float scale) const {
        if (!model.IsSet() || scale <= 0.0f)
            return;
        HIKARI::GameProjectPresentationModelRequest request{};
        request.ownerObjectHandle = owner;
        request.instanceId = id;
        std::strncpy(request.model.assetGuid, model.guid, sizeof(request.model.assetGuid) - 1);
        request.worldTransform.position = position;
        request.worldTransform.rotation = rotation;
        request.worldTransform.scale = {scale, scale, scale};
        models.Submit(request);
    }
};

} // namespace

SerpentBodyModels::EyePlace SerpentBodyModels::Eye(const SerpentLook& look, float radius) {
    const float unit = HeadUnit(look, radius);
    // 頭を煙で作っている時は、煙の頭の形の面の上の目（資産が頭の形をずらして置いた分だけ、前・下）。
    if (!look.coreSolidBody && look.coreHeadSmokeEffect.IsSet()) {
        EyePlace place;
        place.forward = HeadShift(look, radius) + (kSmokeEyeForward + kSmokeHeadForward) * unit;
        place.up = (kSmokeEyeUp + kSmokeHeadUp) * unit;
        place.side = kSmokeEyeSide * unit;
        place.shaped = true;
        place.axis = Normalize(kSmokeEyeAxis, Vec3{0.0f, 0.0f, -1.0f});
        // 外へ開く向きは、長い方の向きに直角にする。
        place.facing = Normalize(Difference(kSmokeEyeFacing, Scale(place.axis, Dot(kSmokeEyeFacing, place.axis))),
                                 Vec3{1.0f, 0.0f, 0.0f});
        return place;
    }
    return {HeadShift(look, radius) + kEyeForward * unit, kEyeUp * unit, kEyeSide * unit};
}

Vec3 SerpentBodyModels::SmokeHeadPoint(const SerpentState& serpent, const SerpentLook& look, float radius, Vec3 model) {
    const Vec3 forward = Normalize(FaceForward(serpent), Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 up = HeadUp(serpent, look);
    const Vec3 right = Cross(up, forward);
    const float unit = HeadUnit(look, radius);
    return Add(Add(serpent.headPosition,
                   Scale(forward, HeadShift(look, radius) + (model.z + kSmokeHeadForward) * unit)),
               Add(Scale(up, (model.y + kSmokeHeadUp) * unit), Scale(right, model.x * unit)));
}

HIKARI::GameProjectTransform SerpentBodyModels::HeadTransform(const SerpentState& serpent, const SerpentLook& look,
                                                              float radius) {
    const Vec3 forward = Normalize(FaceForward(serpent), Vec3{0.0f, 0.0f, 1.0f});
    const float unit = HeadUnit(look, radius);
    HIKARI::GameProjectTransform transform{};
    transform.position = Add(serpent.headPosition, Scale(forward, HeadShift(look, radius)));
    transform.rotation = Facing(forward, HeadUp(serpent, look));
    transform.scale = {unit, unit, unit};
    return transform;
}

float SerpentBodyModels::BodyReach(const SerpentLook& look) {
    return kBodyReach * look.coreModelScale / std::max(look.coreBodyScale, 0.01f);
}

float SerpentBodyModels::HeadScale(const SerpentLook& look, float radius) {
    return std::max(radius * look.coreHeadScale, 0.01f);
}

float SerpentBodyModels::HeadBack(const SerpentLook& look, float radius) {
    return HeadScale(look, radius) * std::max(kSmokeHeadBack - look.coreHeadForward, 0.0f);
}

Vec3 SerpentBodyModels::HeadUp(const SerpentState& serpent, const SerpentLook& look) {
    return Upright(FaceUp(serpent), Normalize(FaceForward(serpent), Vec3{0.0f, 0.0f, 1.0f}), look.state.eyeUp);
}

Vec3 SerpentBodyModels::Dorsal(Vec3 previous, Vec3 tangent) {
    return Upright(previous, tangent, Vec3{0.0f, 1.0f, 0.0f});
}

float SerpentBodyModels::Roar(const SerpentState& serpent, const SerpentLook& look) {
    if (serpent.roarSeconds < 0.0f || serpent.roarSeconds >= look.coreRoarSeconds + kRoarClose)
        return 0.0f;
    return Smoothstep(serpent.roarSeconds / kRoarOpen) *
           (1.0f - Smoothstep((serpent.roarSeconds - look.coreRoarSeconds) / kRoarClose));
}

float SerpentBodyModels::BodyRadius(const SerpentLook& look, float radius, float length, float arc) {
    const float body = std::max(radius * look.coreBodyScale, 0.01f);
    const float neck = Smoothstep((arc - HeadBack(look, radius)) / std::max(look.coreNeckLength * body, 0.05f));
    const float tailLength = std::max(std::min(look.lookTailLength, length * 0.6f), 0.05f);
    const float tail = std::pow(Clamp01((length - arc) / tailLength), 0.65f);
    return body * Lerp(look.coreNeckScale, 1.0f, neck) * std::max(tail, kSmokeTailTip);
}

int SerpentBodyModels::SmokePieces(const SerpentState& serpent, const SerpentLook& look, float radius,
                                   const SerpentSpinePath& path, float length, int limit, SmokePiece* out, float& end) {
    end = 0.0f;
    if (path.count < 2 || limit <= 0)
        return 0;
    const float unit = Unit(look, radius);
    const float segment = 2.0f * kBodyPieceLength;
    const float spacing = std::clamp(look.fluidChunkSpacing, 0.5f, 1.2f);
    const float tip = std::clamp(look.fluidChunkTailTip, 0.05f, 1.0f);
    // 頭の煙の形（頭のモデルの輪郭）のすぐ後ろから並べる。少し重ねて、頭の後ろの端の段を煙に埋める。
    const float first = BodyStart(look, radius) - segment * unit * kSmokeHeadOverlap;
    const float tailLength = std::max(kTailLength * unit, 0.05f);
    // 尾の先から fromEnd (m) 手前の所の太さ（体の太さに対する倍率）。
    const auto taper = [&](float fromEnd) {
        return std::max(std::pow(Clamp01(fromEnd / tailLength), kSmokeTaperPower), tip);
    };
    // 尾（細くなる所）に要る節の数を数え、残りを太い節に使う。そこまでで届く長さより体が長ければ、尾を前へ寄せる。
    int tailCount = 0;
    for (float left = tailLength; left > 0.0f && tailCount < limit; ++tailCount)
        left -= segment * unit * taper(left) * spacing;
    const float reach =
        first + static_cast<float>(std::max(limit - tailCount, 0)) * segment * unit * spacing + tailLength;
    end = std::min(length, reach);

    const Vec3 forward = Normalize(FaceForward(serpent), Vec3{0.0f, 0.0f, 1.0f});
    Vec3 dorsal = HeadUp(serpent, look);
    int count = 0;
    for (float from = first; count < limit && from < end - 0.05f; ++count) {
        // 節の太さは、節の真ん中の所の太さ。
        const float rough = segment * unit * taper(end - from);
        const float scale = unit * taper(end - from - 0.5f * rough);
        const float piece = segment * scale;
        const Vec3 front = path.Smooth(from);
        const Vec3 rear = path.Smooth(from + piece);
        const Vec3 tangent = Normalize(Difference(rear, front), Scale(forward, -1.0f));
        dorsal = Dorsal(dorsal, tangent);
        HIKARI::GameProjectTransform& transform = out[count].transform;
        transform.position = Lerp(front, rear, 0.5f);
        transform.rotation = Facing(Scale(tangent, -1.0f), dorsal);
        transform.scale = {scale, scale, scale};
        from += piece * spacing;
    }
    return count;
}

void SerpentBodyModels::Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, const SerpentState* serpent,
                             SerpentLook& look) {
    // 体をすべて煙で見せる時は、モデルを 1 つも出さない（目も、頭の煙のエフェクトの中の熱い煙で光らせる）。
    if (!look.coreEnabled || !look.coreSolidBody || !look.lookEnabled || serpent == nullptr ||
        serpent->mode == SerpentMode::Hidden || serpent->presence <= 0.01f || serpent->spineCount < 2 ||
        serpent->bodyRadius <= 0.0f)
        return;
    const Sender sender{world.GetPresentationModels(), owner.GetHandle().value};
    if (!sender.models.IsValid())
        return;

    // 現れ方は、大きさで見せる（実体は透けさせられない）。
    const float presence = Smoothstep(serpent->presence);
    const float radius = serpent->bodyRadius * look.lookRadiusScale * look.state.fluid.radiusScale;
    const Vec3 forward = Normalize(FaceForward(*serpent), Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 up = HeadUp(*serpent, look);

    const HIKARI::GameProjectTransform head = HeadTransform(*serpent, look, radius);
    // 頭（目も入っている）。
    sender.Send(kHeadId, look.coreHeadModel, head.position, head.rotation, head.scale.x * presence);

    const SerpentSpinePath path = SerpentSpinePath::Build(*serpent, serpent->headPosition);
    const float length = std::min(path.total, serpent->bodyLength);
    if (path.count < 2 || length < 0.5f)
        return;
    // 部品 1 つを、道筋の from〜to (m) の弦に合わせて置く（隣の部品と、端の点が同じになる）。背の向きは、頭から最小の
    // 回転で運ぶ（体がねじれない）。雲海の下に沈みきった部品は出さない。
    // 頭の中心より前（長さが負）の所は、頭と同じ向きにまっすぐ延ばす。
    const auto pointAt = [&](float arc) {
        return arc >= 0.0f ? path.Smooth(arc) : Add(serpent->headPosition, Scale(forward, -arc));
    };
    Vec3 dorsal = up;
    const auto place = [&](uint64_t id, const HIKARI::Model& model, float from, float to, float scale) {
        const Vec3 front = pointAt(from);
        const Vec3 rear = pointAt(to);
        const Vec3 tangent = Normalize(Difference(rear, front), Scale(forward, -1.0f));
        dorsal = Dorsal(dorsal, tangent);
        const Vec3 at = Lerp(front, rear, 0.5f);
        if (at.y + scale * 2.0f > look.lookSeaHeight)
            sender.Send(id, model, at, Facing(Scale(tangent, -1.0f), dorsal), scale * presence);
    };

    // 体：頭の後ろから尾の付け根まで、一節の前半・後半を交互に並べる。少し重ねて、曲がった所の外側の隙間を減らす。
    // 最後の 1 つは尾の付け根に重なってよい（尾は、体の長さに合わせて連続に動く。部品の数が変わる時に尾が跳ばない）。
    const float unit = Unit(look, radius);
    const float piece = kBodyPieceLength * unit;
    const float step = piece * std::clamp(look.corePieceSpacing, 0.5f, 1.0f);
    const float first = BodyStart(look, radius);
    TailPlace tail = PlaceTail(look, radius, length);
    tail.start = std::min(tail.start, first + step * static_cast<float>(kBodyLimit));
    for (int index = 0; index < kBodyLimit; ++index) {
        const float from = first - (piece - step) + step * static_cast<float>(index);
        if (from >= tail.start)
            break;
        place(kBodyBase + static_cast<uint64_t>(index),
              index % 2 == 0 ? look.coreBodyFrontModel : look.coreBodyRearModel, from, from + piece, unit);
    }

    // 尾：4 つの部品を続けて並べる。
    const HIKARI::Model* tails[kTailPieces] = {&look.coreTailModel1, &look.coreTailModel2, &look.coreTailModel3,
                                               &look.coreTailModel4};
    const float tailPiece = kTailPieceLength * tail.unit;
    for (int index = 0; index < kTailPieces; ++index) {
        const float from = tail.start + tailPiece * static_cast<float>(index);
        place(kTailBase + static_cast<uint64_t>(index), *tails[index], from, from + tailPiece, tail.unit);
    }
}

} // namespace Project_TD2_2
