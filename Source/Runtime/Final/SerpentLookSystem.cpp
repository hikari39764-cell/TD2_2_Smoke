#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Game.h"
#include "HIKARI/Project/GameFlowViews.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "FinalPhaseComponent.h"
#include "SerpentBodyModels.h"
#include "SerpentBodyRender.h"
#include "SerpentBodyShape.h"
#include "SerpentComponent.h"
#include "SerpentFluid.h"
#include "SerpentMistFluid.h"
#include "SerpentLookComponent.h"

namespace Project_TD2_2 {
namespace {

// シェーダーの置き場（プロジェクトのフォルダから）：煙の管と、雷の帯。
constexpr std::u8string_view kSmokeShader = u8"Data/Final/Shaders/SerpentBody.hlsl";
constexpr std::u8string_view kBoltShader = u8"Data/Final/Shaders/SerpentBolt.hlsl";

// 今の場面のファイルから上へたどって、シェーダーのファイルを探す（絶対パス。UTF-8）。無ければ空。
std::string FindShader(const HIKARI::WorldView& world, std::u8string_view shader) {
    char buffer[1024]{};
    uint32_t length = 0u;
    if (!world.GetSceneFlow().GetCurrentSceneFilePath(buffer, sizeof(buffer), length) || length == 0u)
        return {};
    std::filesystem::path folder =
        std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(buffer), length)).parent_path();
    std::error_code error{};
    for (int depth = 0; depth < 8 && !folder.empty(); ++depth) {
        const std::filesystem::path candidate = folder / std::filesystem::path(shader);
        if (std::filesystem::is_regular_file(candidate, error)) {
            const std::u8string text = candidate.u8string();
            return std::string(reinterpret_cast<const char*>(text.data()), text.size());
        }
        if (!folder.has_parent_path() || folder.parent_path() == folder)
            break;
        folder = folder.parent_path();
    }
    return {};
}

} // namespace

// 大蛇の見た目。描画の面（SerpentBodyRender）を世界に登録し、毎フレーム、煙の管（体・霧の塊）と雷の折れ線を作って渡す。
// 中の実体のモデルと、流体の煙も、ここから毎フレーム出す。
// 物理の姿勢の補間（120）とボス（125）の後。
struct SerpentLookLate : HIKARI::System {
    HIKARI_SYSTEM(SerpentLookLate)
    HIKARI_LATE_ORDER(128)
    HIKARI_USES(SerpentLook, Serpent, FinalPhase)

    void OnStart() override {
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        render_ = std::make_unique<SerpentBodyRender>();
        frame_ = std::make_unique<SerpentBodyFrame>();
        registered_ = world.AddRenderSurfaceExtension(*render_);
        if (!registered_)
            GameLog::Warn("Serpent", "大蛇の描画を世界に登録できません");
    }

    void LateUpdate(float dt) override {
        if (!registered_)
            return;
        HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
        frame_->tubeCount = 0;
        frame_->ringCount = 0;
        frame_->boltPointCount = 0;
        bool found = false;
        ComponentLookup::ForEachGame<SerpentLook>([&](HIKARI::ObjectView object, SerpentLook& look) {
            if (found)
                return;
            found = true;
            SerpentBodyShape::Advance(look, dt);
            // 確認用の動きが入っていれば、それを描く。無ければ、規則の部品（Serpent）の状態を描く。
            const SerpentState* serpent = nullptr;
            const Serpent* rulesPart = nullptr;
            if (SerpentPreview::Step(look, dt)) {
                serpent = &look.state.preview;
            } else {
                ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& rules) {
                    if (serpent == nullptr) {
                        serpent = &rules.state;
                        rulesPart = &rules;
                    }
                });
            }
            const FinalPhase* final = nullptr;
            ComponentLookup::ForEachGame<FinalPhase>([&](HIKARI::ObjectView, FinalPhase& phase) {
                if (final == nullptr)
                    final = &phase;
            });
            if (serpent != nullptr) {
                SerpentBodyShape::Build(*serpent, look, *frame_);
                SerpentMistShape::Build(*serpent, look, *frame_);
                SerpentBoltShape::Build(*serpent, look, *frame_);
            }
            // 中の実体（頭・体・尾のモデル）。頭の上の向きは、煙の管が決めた物を使う。
            SerpentBodyModels::Step(world, object, serpent, look);
            // 入りの演出だけの見た目（最後の一発の光の筋は、大蛇が現れる前に出る）。
            FinalShowShape::Build(serpent, final, look, dt, *frame_);
            // 体の流体の煙（雲海を破った時刻を使うので、演出の見た目の後）。
            SerpentFluid::Step(world, object, rulesPart, serpent, look, dt);
            // 霧の塊の流体の煙（プレイヤーに付いて動く域）。
            SerpentMistFluid::Step(world, object, serpent, look, dt);
            SerpentBoltEffects::Step(world, serpent, look, dt);
        });
        if (found && !shaderSearched_) {
            // 大蛇のいる場面でだけ、シェーダーを探して先に作っておく（初めて描くフレームで止まらないように）。
            shaderSearched_ = true;
            const std::string smoke = FindShader(world, kSmokeShader);
            const std::string bolt = FindShader(world, kBoltShader);
            if (smoke.empty() || bolt.empty())
                GameLog::Warn("Serpent", "大蛇のシェーダー（Data/Final/Shaders の SerpentBody.hlsl・SerpentBolt.hlsl）が見つかりません");
            else
                GameLog::Info("Serpent", "shaders %s", smoke.c_str());
            render_->SetShaderPaths(smoke, bolt);
            render_->Warm();
        }
        if (frame_->HasWork())
            render_->Submit(*frame_);
        else
            render_->Hide();
    }

    void OnDestroy() override {
        if (registered_ && render_) {
            HIKARI::WorldView world = HIKARI::Extend::CurrentWorld();
            world.RemoveRenderSurfaceExtension(*render_);
        }
        registered_ = false;
        render_.reset();
        frame_.reset();
    }

private:
    std::unique_ptr<SerpentBodyRender> render_;
    std::unique_ptr<SerpentBodyFrame> frame_;
    bool registered_ = false;
    bool shaderSearched_ = false;
};

} // namespace Project_TD2_2
