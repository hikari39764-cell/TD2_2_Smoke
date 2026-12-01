#include "GourdShotGround.h"

#include "HIKARI/Project/ActionViews.h"

namespace Project_TD2_2::GourdShotGround {

bool Find(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 from, float reach, uint64_t ignoredObject,
          HIKARI::GameProjectFloat3& ground) {
    HIKARI::GameProjectPhysicsRaycastQuery query{};
    query.origin = from;
    query.direction = {0.0f, -1.0f, 0.0f};
    query.maxDistance = reach;
    query.filter.ignoredObjectHandle = ignoredObject;
    query.filter.includeTriggers = 0;
    HIKARI::GameProjectPhysicsHit hit{};
    if (!world.GetPhysicsQueries().Raycast(query, hit)) {
        // 当たった相手が地面そのもの（地形）だった時は、その相手を除くと地面が見つからない。除かずに探し直す。
        query.filter.ignoredObjectHandle = 0;
        if (ignoredObject == 0 || !world.GetPhysicsQueries().Raycast(query, hit))
            return false;
    }
    ground = hit.position;
    return true;
}

} // namespace Project_TD2_2::GourdShotGround
