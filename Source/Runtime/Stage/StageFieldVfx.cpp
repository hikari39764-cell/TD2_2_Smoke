#include "StageFieldVfx.h"

#include <cmath>
#include <cstdint>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/SessionMemory.h"
#include "../Common/VfxPlayback.h"
#include "../Player/Player.h"

namespace Project_TD2_2 {
namespace {

// 出す時が来たか：チュートリアルを終えた（ボス戦から・やり直しを含む）か、島を渡った後のやり直しか、プレイヤーが
// startDistance より近い。
bool StartWanted(const StageFieldVfx& field, const HIKARI::GameProjectTransform& at) {
    if (field.startAfterTutorial) {
        const SessionMemory* memory = CurrentSessionMemory();
        if (memory != nullptr && (memory->tutorialDone || !memory->crossedStage.empty()))
            return true;
    }
    if (field.startDistance <= 0.0f)
        return false;
    bool near = false;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) {
        HIKARI::GameProjectTransform transform{};
        if (near || !object.GetWorldTransform(transform))
            return;
        near = std::hypot(transform.position.x - at.position.x, transform.position.z - at.position.z) <
               field.startDistance;
    });
    return near;
}

} // namespace

void StageFieldVfx::OnStart() {
    started = false;
    handle = {};
}

void StageFieldVfx::Update(float) {
    if (!effect.IsSet())
        return;
    const HIKARI::ObjectView self = HIKARI::Extend::ObjectOf(Self());
    HIKARI::GameProjectTransform at{};
    if (!self.GetWorldTransform(at))
        return;
    if (!started) {
        if (!StartWanted(*this, at))
            return;
        started = true;
        const std::string_view name = self.GetName();
        GameLog::InfoBounded<160>("Stage", "FieldVfxStart name=%.*s", static_cast<int>(name.size()), name.data());
    }
    HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
    if (handle.IsValid() && world.GetVfx().IsActive(handle))
        return;
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = VfxPlayback::Reference(effect);
    play.ownerObjectHandle = self.GetHandle().value;
    play.transform = at;
    play.randomSeed = static_cast<uint32_t>(randomSeed);
    play.loopMode = HIKARI::GameProjectVfxLoopMode::Loop;
    handle = world.GetVfx().Play(play);
}

} // namespace Project_TD2_2
