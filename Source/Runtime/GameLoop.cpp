#include <memory>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Game.h"
#include "Boss/BossBehaviorNodes.h"
#include "Boss/BossComponent.h"
#include "Boss/BossSystem.h"
#include "BossBody/BossBodyVisuals.h"
#include "Burn/BurnFieldComponent.h"
#include "Burn/BurnFieldSystem.h"
#include "Final/SerpentRules.h"
#include "Flow/FlowComponent.h"
#include "Flow/FlowSystem.h"
#include "Flow/RetryMenu.h"
#include "Flow/ShowSkip.h"
#include "Gourd/GourdFeedbackSystem.h"
#include "Gourd/GourdShotSystem.h"
#include "Gourd/GourdSystem.h"
#include "Hud/BossHud.h"
#include "Hud/FightEndScreen.h"
#include "Hud/HudPreview.h"
#include "Hud/PlayerHud.h"
#include "Mount/CloudMountSystem.h"
#include "Gourd/GourdComponent.h"
#include "Gourd/GourdShotComponent.h"
#include "Mount/CloudMountComponent.h"
#include "Opening/OpeningComponent.h"
#include "Opening/OpeningRules.h"
#include "Opening/OpeningShow.h"
#include "Player/Player.h"
#include "Player/PlayerDebugComponent.h"
#include "Player/PlayerDebugSystem.h"
#include "Player/PlayerLook.h"
#include "Player/PlayerSystem.h"
#include "Settings/SettingsMenu.h"
#include "Stage/StageBarrier.h"
#include "Stage/StageCrossing.h"
#include "Stage/StageSystem.h"
#include "Tutorial/TutorialFlow.h"
#include "Tutorial/TutorialFlowSystem.h"
#include "Tutorial/TutorialHud.h"
#include "Tutorial/TutorialHudSystem.h"
#include "Tutorial/TutorialSlasher.h"
#include "Tutorial/TutorialSlasherSystem.h"
#include "Tutorial/TutorialTarget.h"
#include "Tutorial/TutorialTargetSystem.h"
#include "Ui/SpriteFont.h"

// ゲーム処理の実行順
// 固定 tick：GameTick（Player → CloudMount → GourdShot → Gourd の要求）
//            → FlowLoop・TutorialLoop・OpeningLoop → GameLoop（PlayerDebug → Player → CloudMount → GourdShot）→ 物理
//            → AfterPhysics（Boss → Serpent → BurnField → PlayerDebug → Player → Gourd）
// PostUpdate：Player → CloudMount → GourdShot → Gourd → Boss、Opening（プレイヤーの模型の根とクリップ）
// LateUpdate：Flow (80) → Tutorial (95) → GameLoop (100) → 物理の姿勢補間 (120) → Boss (125) → Opening (126)
//             → PlayerLook (140) → 演出を飛ばす札 (200) → やり直しの選び (205) → 設定画面 (210)
// PreRender：GameLoop (100) → Boss (125) → Opening (126。流体) → BurnField (130)
// Player の要求は固定 tick の最初に消す。CloudMount・GourdShot・Gourd が入れた要求を物理の前に Player が読む。
// フレームでは、CloudMount が PostUpdate で出したカメラの要求を Player が LateUpdate で読む。
namespace Project_TD2_2 {

struct GameTick : HIKARI::System {
    HIKARI_SYSTEM(GameTick)
    HIKARI_USES(Player, PlayerDebug, CloudMount, Gourd, GourdShot, Boss, Flow, BurnField)

    void FixedUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        const HIKARI::FrameContext& frame = HIKARI::Extend::CurrentFrame();
        PlayerSystem::PreFixedUpdate(world, frame);
        CloudMountSystem::PreFixedUpdate(world, frame);
        GourdShotSystem::PreFixedUpdate(world, frame);
        GourdSystem::PreFixedUpdate(world, frame);
    }
};

struct FlowLoop : HIKARI::System {
    HIKARI_SYSTEM(FlowLoop)
    HIKARI_LATE_ORDER(80)
    HIKARI_USES(Boss, Flow, PlayerHud, BossHud, FightEndScreen, HudPreview)
    HIKARI_AFTER(GameTick)

    void FixedUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        FlowSystem::FixedUpdate(world, HIKARI::Extend::CurrentFrame(), fallbackFlow_);
    }

    void LateUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        FlowSystem::LateUpdate(world, HIKARI::Extend::CurrentFrame(), fallbackFlow_);
    }

private:
    // シーンに Flow 部品が無い時に使う、既定値の流れ。世界につき 1 局ぶんで、世界に付くたびに初めから。
    Flow fallbackFlow_;
};

// チュートリアル。ロックの入れ切り（GameTick）の後、プレイヤーと砲撃（GameLoop）の前に、ロックと照準の相手を練習の的に
// する。的が当たりを数えた後に、課題の流れが課題の量を数えて練習の斬撃を撃たせるかを決め、練習の斬撃が飛んで当たる。カメラの前（Player の LateUpdate 100 の前）に、ボスの側が
// 入れた見る高さを的の高さへ戻し、課題の文を描く。
struct TutorialLoop : HIKARI::System {
    HIKARI_SYSTEM(TutorialLoop)
    HIKARI_LATE_ORDER(95)
    HIKARI_USES(Player, Gourd, StageBarrier, TutorialTarget, TutorialSlasher, TutorialFlow, TutorialHud, SpriteFont)
    HIKARI_AFTER(GameTick)

    void FixedUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        TutorialTargetSystem::FixedUpdate(world, HIKARI::Extend::CurrentFrame());
        TutorialFlowSystem::FixedUpdate(world, HIKARI::Extend::CurrentFrame());
        TutorialSlasherSystem::FixedUpdate(world, HIKARI::Extend::CurrentFrame());
    }

    void LateUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        TutorialTargetSystem::LateUpdate(world, HIKARI::Extend::CurrentFrame());
        TutorialFlowSystem::LateUpdate(world, HIKARI::Extend::CurrentFrame());
        TutorialSlasherSystem::LateUpdate(world, HIKARI::Extend::CurrentFrame());
        TutorialHudSystem::LateUpdate(world, HIKARI::Extend::CurrentFrame());
    }
};

// 開幕の演出。固定 tick ではプレイヤー（GameLoop）の前に、入力を止める頼みと演出の拍を進める。描画のフレームでは、
// PostUpdate でプレイヤーの模型の根とクリップを置き（PlayerLook 140 が読む）、LateUpdate（ボスの後）で覆い・レンズ・
// 速さの線とカメラの渡しの頼みを出し（プレイヤーのカメラは次のフレームに読む）、PreRender で流体へ送る。
struct OpeningLoop : HIKARI::System {
    HIKARI_SYSTEM(OpeningLoop)
    HIKARI_LATE_ORDER(126)
    HIKARI_USES(Opening)
    HIKARI_AFTER(GameTick)

    void FixedUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        OpeningRules::Step(world, HIKARI::Extend::CurrentFrame());
    }

    void PostUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        OpeningShow::Update(world, HIKARI::Extend::CurrentFrame());
    }

    void LateUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        OpeningShow::Late(world, HIKARI::Extend::CurrentFrame());
    }

    void PreRender(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        OpeningShow::PreRender(world, HIKARI::Extend::CurrentFrame());
    }
};

struct GameLoop : HIKARI::System {
    HIKARI_SYSTEM(GameLoop)
    HIKARI_USES(Player, PlayerDebug, CloudMount, Gourd, GourdShot, Boss, Flow, BurnField)
    HIKARI_AFTER(FlowLoop, TutorialLoop, OpeningLoop)

    void OnStart() override {
        // 物理の後に毎 tick 戻るよう、コルーチンを起動する。
        (void)AfterPhysics();
    }

    void FixedUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        const HIKARI::FrameContext& frame = HIKARI::Extend::CurrentFrame();
        PlayerDebugSystem::FixedUpdate(frame);
        PlayerSystem::FixedUpdate(world, frame);
        CloudMountSystem::FixedUpdate(world, frame);
        GourdShotSystem::FixedUpdate(world, frame);
    }

    void PostUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        const HIKARI::FrameContext& frame = HIKARI::Extend::CurrentFrame();
        PlayerSystem::Update(world, frame);
        CloudMountSystem::Update(world, frame);
        GourdShotSystem::Update(world, frame);
        GourdSystem::Update(world, frame);
        BossSystem::Update(world, frame);
    }

    void LateUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        const HIKARI::FrameContext& frame = HIKARI::Extend::CurrentFrame();
        PlayerSystem::LateUpdate(world, frame);
        CloudMountSystem::LateUpdate(world, frame);
        GourdShotSystem::LateUpdate(world, frame);
        GourdSystem::LateUpdate(world, frame);
        GourdFeedbackSystem::LateUpdate(world, frame);
    }

    void PreRender(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        const HIKARI::FrameContext& frame = HIKARI::Extend::CurrentFrame();
        PlayerSystem::PreRender(world, frame);
        GourdShotSystem::PreRender(world, frame);
        GourdSystem::PreRender(world, frame);
    }

    void OnDestroy() override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        GourdShotSystem::OnWorldDetached(world);
        GourdSystem::OnWorldDetached(world);
    }

private:
    HIKARI::Task AfterPhysics() {
        for (;;) {
            co_await HIKARI::WaitFixed{};
            HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
            const HIKARI::FrameContext& frame = HIKARI::Extend::CurrentFrame();
            BossSystem::FixedUpdate(world, frame, bossBrains_);
            // 大蛇はボスの後（第 3 段階の入りの演出の拍が、この tick に段階を切り替える）。
            SerpentSystem::FixedUpdate(world, frame);
            BurnFieldSystem::FixedUpdate(world, frame);
            PlayerDebugSystem::PostFixedUpdate(frame);
            PlayerSystem::PostFixedUpdate(frame);
            GourdSystem::PostFixedUpdate(world, frame);
        }
    }

    // ボスが技を聞く相手（ふだんは行動ツリー）。世界につき 1 組。
    BossBrains bossBrains_;
};

struct BossLate : HIKARI::System {
    HIKARI_SYSTEM(BossLate)
    HIKARI_LATE_ORDER(125)
    HIKARI_USES(Boss)

    void LateUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        BossSystem::LateUpdate(world, HIKARI::Extend::CurrentFrame());
    }

    void PreRender(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        BossSystem::PreRender(world, HIKARI::Extend::CurrentFrame());
    }

    void OnDestroy() override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        BossSystem::OnWorldDetached(world);
    }
};

// プレイヤーの見た目。物理の姿勢の補間（120）の後に描画の姿から速さと加速を出し、
// 骨の動画の評価（150）の前にクリップと骨の足し分を渡す。
struct PlayerLookLate : HIKARI::System {
    HIKARI_SYSTEM(PlayerLookLate)
    HIKARI_LATE_ORDER(140)
    HIKARI_USES(Player, PlayerLook, Gourd, GourdShot)

    void LateUpdate(float dt) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        PlayerLookSystem::LateUpdate(world, HIKARI::Extend::CurrentFrame().fixedInterpolationAlpha, dt);
    }
};

// 場の仕掛け（通れない壁・島の渡りの霧）。壁の当たりはプレイヤーが動く前に置き、霧と壁の霞は描く前に出す。
struct StageLoop : HIKARI::System {
    HIKARI_SYSTEM(StageLoop)
    HIKARI_USES(Player, StageBarrier, StageCrossing)
    HIKARI_AFTER(GameTick)

    void FixedUpdate(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        StageSystem::FixedUpdate(world, HIKARI::Extend::CurrentFrame());
    }

    void PreRender(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        StageSystem::PreRender(world, HIKARI::Extend::CurrentFrame());
    }
};

struct BurnFieldLate : HIKARI::System {
    HIKARI_SYSTEM(BurnFieldLate)
    HIKARI_LATE_ORDER(130)
    HIKARI_USES(BurnField)

    void PreRender(float) override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        BurnFieldSystem::PreRender(world, HIKARI::Extend::CurrentFrame());
    }
};

// 設定画面。ほかの画面の字を全部描いた後（LateUpdate の最後の方）に、上へ重ねる。
struct SettingsLoop : HIKARI::System {
    HIKARI_SYSTEM(SettingsLoop)
    HIKARI_LATE_ORDER(210)
    HIKARI_USES(SettingsMenu)

    void LateUpdate(float) override { SettingsMenuSystem::LateUpdate(); }
};

// 演出を飛ばす長押しの札。戦いの HUD・チュートリアルの字の後、負けた後の選び（205）の前に重ねる。
struct ShowSkipLoop : HIKARI::System {
    HIKARI_SYSTEM(ShowSkipLoop)
    HIKARI_LATE_ORDER(200)
    HIKARI_USES(ShowSkip)

    void LateUpdate(float) override { ShowSkipSystem::LateUpdate(); }
};

// 負けた後のやり直しの選び。戦いの HUD（負けの画面の色）の後、設定画面の前に重ねる。
struct RetryLoop : HIKARI::System {
    HIKARI_SYSTEM(RetryLoop)
    HIKARI_LATE_ORDER(205)
    HIKARI_USES(RetryMenu)

    void LateUpdate(float dt) override { RetryMenuSystem::LateUpdate(dt); }
};

// 行動ツリーと演出のプレビューは編集時にも使う。
//   * 行動ツリーのボスの節は、ボスのいないシーンを開いている時も編集器が知っているように、ここでも持っておく
//     （登録は GameLoop の行動ツリーと分け合う）。
//   * 演出ワークスペースがボスの登場・変わり目の資産を流している間、役者・骨格の体をその時刻の姿にする。
//     BossLate（125）と同じ位置で走る。
struct EditorSupport : HIKARI::System {
    HIKARI_SYSTEM_EDITOR(EditorSupport)
    HIKARI_LATE_ORDER(125)

    void OnStart() override { bossNodes_ = BossBehaviorNodes::Acquire(); }

    void LateUpdate(float) override {
        if (HIKARI::Scene::IsPlaying())
            return;
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        BossBodyVisuals::UpdatePreviews(world);
    }

    void OnDestroy() override { bossNodes_.reset(); }

private:
    std::shared_ptr<BossBehaviorNodes> bossNodes_;
};

} // namespace Project_TD2_2
