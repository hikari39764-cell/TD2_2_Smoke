#include "CombatHud.h"

#include "../Common/ComponentLookup.h"
#include "BossHud.h"
#include "BossHudDraw.h"
#include "BossNameCard.h"
#include "BossNameCardDraw.h"
#include "FightEndScreen.h"
#include "FightEndScreenDraw.h"
#include "HudPreview.h"
#include "PlayerHud.h"
#include "PlayerHudDraw.h"

namespace Project_TD2_2::CombatHud {

void Draw(HIKARI::WorldView& world, const HudInput& actual) {
    // 見本を置いていて番号が 0 でなければ、実際の値の代わりに見本の値で描く。
    HudInput input = actual;
    bool preview = false;
    ComponentLookup::ForEachGame<HudPreview>([&](HIKARI::ObjectView, HudPreview& sample) {
        if (preview)
            return;
        preview = true;
        HudPreviewRules::Apply(sample, input);
    });
    bool player = false;
    ComponentLookup::ForEachGame<PlayerHud>([&](HIKARI::ObjectView, PlayerHud& hud) {
        if (player)
            return;
        player = true;
        PlayerHudDraw::Draw(hud, input);
    });
    // ボスの名前（登場の演出の見得）：出ている間と消えていく間は、ボスの条を出さない（名前が消えきってから条が開く）。
    bool named = false;
    bool nameUp = false;
    ComponentLookup::ForEachGame<BossNameCard>([&](HIKARI::ObjectView, BossNameCard& card) {
        if (named)
            return;
        named = true;
        nameUp = BossNameCardDraw::Draw(card, input);
    });
    if (nameUp)
        input.bossShown = false;
    bool boss = false;
    ComponentLookup::ForEachGame<BossHud>([&](HIKARI::ObjectView, BossHud& hud) {
        if (boss)
            return;
        boss = true;
        BossHudDraw::Draw(hud, input);
    });
    bool screen = false;
    ComponentLookup::ForEachGame<FightEndScreen>([&](HIKARI::ObjectView object, FightEndScreen& end) {
        if (screen)
            return;
        screen = true;
        FightEndScreenDraw::Draw(world, object, end, input);
    });
}

} // namespace Project_TD2_2::CombatHud
