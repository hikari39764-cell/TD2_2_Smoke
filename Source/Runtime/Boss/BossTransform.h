#pragma once

#include "HIKARI/Project/WorldView.h"
#include "BossComponent.h"
#include "BossIntroComponent.h"
#include "BossPhaseShiftComponent.h"
#include "../Final/FinalPhaseComponent.h"

namespace Project_TD2_2 {

// ボスの体の物体の置き場所：足元の高さに浮遊のゆれを足し、向きだけで回す。
// 撃破の後は縮めて消し、登場の演技の前と間は舞台に止める。第 3 段階の入りでは崖の縁の舞台に止める（落下を含む）。
class BossTransform final {
public:
    // 規則の tick の終わりに、体の物体の変換を書く（体の姿勢は骨格の体の動画が見せる）。intro・shift・final は同じ
    // 物体の登場・変わり目・第 3 段階の入りの部品（無ければ nullptr）。
    static void Apply(HIKARI::ObjectView object, Boss& boss, const BossIntro* intro, const BossPhaseShift* shift,
                      const FinalPhase* final);
};

} // namespace Project_TD2_2
