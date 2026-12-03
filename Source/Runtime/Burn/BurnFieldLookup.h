#pragma once

#include "../Common/ComponentLookup.h"
#include "BurnFieldComponent.h"

namespace Project_TD2_2::BurnFieldLookup {

enum class Initialize { Skip, IfNeeded };

// ボスは燃える地面より先に動くので、固定 tick から使う時は格子をその場で作る。
inline void InitializeField(HIKARI::ObjectView object, BurnField& field) {
    if (field.initialized)
        return;
    field.initialized = true;
    HIKARI::GameProjectTransform transform{};
    if (object.GetWorldTransform(transform))
        field.map.Reset(transform.position, transform.position.y, field.fieldSize, field.cellSize);
}

template <class Visitor>
void FirstReadyField(Initialize initialize, Visitor&& visit) {
    bool visited = false;
    ComponentLookup::ForEachGame<BurnField>([&](HIKARI::ObjectView object, BurnField& field) {
        if (visited || !field.enabled)
            return;
        if (initialize == Initialize::IfNeeded)
            InitializeField(object, field);
        if (!field.map.IsReady())
            return;
        visited = true;
        visit(object, field);
    });
}

} // namespace Project_TD2_2::BurnFieldLookup
