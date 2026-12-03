#include "BurnField.h"

#include <cmath>

#include "../Common/VectorMath.h"
#include "BurnFieldLookup.h"

namespace Project_TD2_2 {
namespace {

using VectorMath::kPi;

} // namespace

void BurnFieldAccess::PaintSegment(HIKARI::WorldView&, HIKARI::GameProjectFloat3 a, HIKARI::GameProjectFloat3 b,
                                   float width, float seconds) {
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        field.map.PaintSegment(a, b, width, seconds);
    });
}

void BurnFieldAccess::PaintRing(HIKARI::WorldView&, HIKARI::GameProjectFloat3 center, float radius, float width,
                                float seconds) {
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        field.map.PaintRing(center, radius, width, seconds);
    });
}

void BurnFieldAccess::PaintDisc(HIKARI::WorldView&, HIKARI::GameProjectFloat3 center, float radius, float seconds) {
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        field.map.PaintDisc(center, radius, seconds);
    });
}

bool BurnFieldAccess::IsBurning(HIKARI::WorldView&, HIKARI::GameProjectFloat3 point) {
    bool burning = false;
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        burning = field.map.IsBurning(point);
    });
    return burning;
}

float BurnFieldAccess::GetBurningFraction(HIKARI::WorldView&) {
    float fraction = 0.0f;
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        const float arena = kPi * field.arenaRadius * field.arenaRadius;
        fraction = arena > 0.0f ? field.map.BurningArea() / arena : 0.0f;
    });
    return fraction;
}

size_t BurnFieldAccess::GatherClusters(HIKARI::WorldView&, HIKARI::GameProjectFloat3 origin, float clusterSize,
                                       BurnCluster* out, size_t capacity) {
    size_t found = 0;
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        found = field.map.GatherClusters(origin, clusterSize, out, capacity);
    });
    return found;
}

float BurnFieldAccess::ClearCluster(HIKARI::WorldView&, const BurnCluster& cluster) {
    float cleared = 0.0f;
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        cleared = field.map.ClearCluster(cluster);
    });
    return cleared;
}

float BurnFieldAccess::GetBurningArea(HIKARI::WorldView&) {
    float area = 0.0f;
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded,
                                     [&](HIKARI::ObjectView, BurnField& field) { area = field.map.BurningArea(); });
    return area;
}

void BurnFieldAccess::AddBlast(HIKARI::WorldView&, HIKARI::GameProjectFloat3 position, float radius,
                               BurnBlastKind kind) {
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        if (field.blastCount < field.blasts.size() && radius > 0.0f)
            field.blasts[field.blastCount++] = {position, radius, kind};
    });
}

void BurnFieldAccess::AddJet(HIKARI::WorldView&, HIKARI::GameProjectFloat3 position,
                             HIKARI::GameProjectFloat3 direction, float scale) {
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        const float length = std::hypot(direction.x, direction.z);
        if (!(length > 0.0f) || !(field.jetSeconds > 0.0f) || !(scale > 0.0f))
            return;
        const HIKARI::GameProjectFloat3 forward{direction.x / length, 0.0f, direction.z / length};
        // 体の手前（攻撃の来た側）から入れ始め、入れる点が体を通り抜ける。
        const float back = 0.5f * field.jetTravel * field.jetSeconds;
        field.jet = {{position.x - forward.x * back, position.y, position.z - forward.z * back},
                     forward,
                     scale,
                     field.jetSeconds};
    });
}

} // namespace Project_TD2_2
