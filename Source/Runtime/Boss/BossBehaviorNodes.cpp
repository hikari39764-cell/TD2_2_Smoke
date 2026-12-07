#include "BossBehaviorNodes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <string_view>

#include "BossFrame.h"
#include "BossReactionNodes.h"
#include "BossRules.h"
#include "BossSelection.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {

using namespace HIKARI::BEHAVIOR;

// 編集器の節の一覧での分類。
constexpr char kCategory[] = "ボス 霞武士";

BossThought* ThoughtOf(void* user) { return BossBehaviorNodes::ThoughtOf(user); }

// ---- 待ち（横歩き）：行動の間、最小〜最大 F のどれかだけ待つ。待つ間の横歩きは実行器の待機の動き。 ----

enum : uint32_t { kWaitMinFrames, kWaitMaxFrames };
constexpr ParamDesc kWaitParams[] = {
    {"minFrames", ValueType::Int, "待ち 最小", 20.0, nullptr, false, nullptr,
     "行動の間の待ちの短い方。1 F は 1/60 秒。", 0.0, 0.0, "F"},
    {"maxFrames", ValueType::Int, "待ち 最大", 110.0, nullptr, false, nullptr,
     "行動の間の待ちの長い方。待つたびに最小〜最大のどれかになる。", 0.0, 0.0, "F"},
};

struct WaitState {
    int32_t frames;
    int32_t elapsed;
};

void StartWait(INodeContext& context, void* state, void* user) noexcept {
    auto& wait = *static_cast<WaitState*>(state);
    const float low = static_cast<float>(std::max<int64_t>(0, context.ParamInt(kWaitMinFrames)));
    const float high = std::max(low, static_cast<float>(context.ParamInt(kWaitMaxFrames)));
    wait.frames = static_cast<int32_t>(std::floor(low + (high - low) * context.Random() + 0.5f));
    if (const BossThought* thought = ThoughtOf(user)) {
        GameLog::InfoBounded<96>("Boss", "Wait tick=%llu frames=%d",
                                 static_cast<unsigned long long>(thought->boss.tick), wait.frames);
    }
}

Status TickWait(INodeContext&, void* state, void* user) noexcept {
    const BossThought* thought = ThoughtOf(user);
    if (thought == nullptr)
        return Status::Failure;
    auto& wait = *static_cast<WaitState*>(state);
    // 待ちは待機中の tick だけを数える（後隙の間に始まっても、待機に戻ってから数える）。
    if (thought->moment == BossBrainMoment::Idle)
        ++wait.elapsed;
    return wait.elapsed >= wait.frames ? Status::Success : Status::Running;
}

bool WaitProgress(INodeContext&, const void* state, void*, NodeProgress& out) noexcept {
    const auto& wait = *static_cast<const WaitState*>(state);
    if (wait.frames <= 0)
        return false;
    out.current = static_cast<float>(std::min(wait.elapsed, wait.frames));
    out.total = static_cast<float>(wait.frames);
    out.fraction = out.current / out.total;
    std::snprintf(out.text, sizeof(out.text), "%d / %d F", std::min(wait.elapsed, wait.frames), wait.frames);
    return true;
}

// ---- 連続攻撃された：seconds 秒以内に hits 回当てられた（待機中か後隙の間だけ成り立つ）。 ----

enum : uint32_t { kPressuredHits, kPressuredSeconds, kPressuredCooldown };
constexpr ParamDesc kPressuredParams[] = {
    {"hits", ValueType::Int, "連続攻撃とみなす命中数", 2.0, nullptr, false, nullptr,
     "この回数だけ当てられたら成り立つ。"},
    {"seconds", ValueType::Float, "…を数える時間", 4.0, nullptr, false, nullptr,
     "この時間のうちに当てられた命中を数える。", 0.0, 20.0, "s"},
    {"cooldown", ValueType::Float, "反応の間隔", 6.0, nullptr, false, nullptr,
     "割り込みの技を出した後、この時間は成り立たない。", 0.0, 60.0, "s"},
};

Status TickPressured(INodeContext& context, void*, void* user) noexcept {
    BossThought* thought = ThoughtOf(user);
    if (thought == nullptr ||
        (thought->moment != BossBrainMoment::Idle && thought->moment != BossBrainMoment::Recovery))
        return Status::Failure;
    if (!BossSelection::IsPressured(thought->boss, static_cast<int>(context.ParamInt(kPressuredHits)),
                                    context.ParamFloat(kPressuredSeconds)))
        return Status::Failure;
    thought->pressureArmed = true;
    thought->pressureCooldown = context.ParamFloat(kPressuredCooldown);
    return Status::Success;
}

// ---- フェーズ・HP：いまのフェーズが phaseAtLeast 以上で、HP が healthAtMost % 以下。 ----

enum : uint32_t { kSituationPhase, kSituationHealth };
constexpr ParamDesc kSituationParams[] = {
    {"phaseAtLeast", ValueType::Int, "フェーズ（以上）", 1.0, nullptr, false, nullptr,
     "いまのフェーズがこの数以上なら成り立つ。"},
    {"healthAtMost", ValueType::Float, "HP（以下）", 100.0, nullptr, false, nullptr,
     "ボスの HP がこの割合以下なら成り立つ。", 0.0, 100.0, "%"},
};

Status TickSituation(INodeContext& context, void*, void* user) noexcept {
    const BossThought* thought = ThoughtOf(user);
    if (thought == nullptr)
        return Status::Failure;
    return thought->situation.phase >= context.ParamInt(kSituationPhase) &&
                   thought->situation.healthPercent <= static_cast<double>(context.ParamFloat(kSituationHealth))
               ? Status::Success
               : Status::Failure;
}

// ---- 大技の番：HP の区切りを切った後の次の手か、決めた手数ごと。 ----
// 区切りは「HP（2 本の合計）がこの割合以下」。まとめて 2 つ切った時の大技は 1 回。

enum : uint32_t { kBigFirst, kBigSecond, kBigThird, kBigMovesMin, kBigMovesMax, kBigMovesPhase };
constexpr ParamDesc kBigParams[] = {
    {"health1", ValueType::Float, "HP の区切り 1", 75.0, nullptr, false, nullptr,
     "HP がこの割合以下になった次の手で大技（0 で使わない）。", 0.0, 100.0, "%"},
    {"health2", ValueType::Float, "HP の区切り 2", 50.0, nullptr, false, nullptr,
     "2 つ目の区切り（0 で使わない）。", 0.0, 100.0, "%"},
    {"health3", ValueType::Float, "HP の区切り 3", 25.0, nullptr, false, nullptr,
     "3 つ目の区切り（0 で使わない）。", 0.0, 100.0, "%"},
    {"movesMin", ValueType::Int, "手数 最小", 5.0, nullptr, false, nullptr,
     "前の大技からこの数〜最大の数だけ攻撃したら、次は大技。かわし返しも数える。歩きとコンボの続きは数えない。"},
    {"movesMax", ValueType::Int, "手数 最大", 6.0, nullptr, false, nullptr, "0 にすると手数では出さない。"},
    {"movesPhase", ValueType::Int, "手数で出すフェーズ（以上）", 2.0, nullptr, false, nullptr,
     "手数による大技は、このフェーズから。"},
};

Status TickBigDue(INodeContext& context, void*, void* user) noexcept {
    BossThought* thought = ThoughtOf(user);
    // 後隙は切り上げない（大技のために、咎められる隙を削らない）。
    if (thought == nullptr ||
        (thought->moment != BossBrainMoment::Idle && thought->moment != BossBrainMoment::Walking))
        return Status::Failure;
    BossBrainMemory& memory = thought->boss.brain;
    const double health = thought->situation.healthPercent;
    int crossed = 0;
    for (const uint32_t index : {kBigFirst, kBigSecond, kBigThird}) {
        const double border = static_cast<double>(context.ParamFloat(index));
        crossed += border > 0.0 && health <= border ? 1 : 0;
    }
    // 満タンに戻ったら（やり直し）、区切りを数え直す。
    if (health >= 99.9)
        memory.bigServed = 0;
    memory.bigCrossed = crossed;
    const int most = static_cast<int>(context.ParamInt(kBigMovesMax));
    bool byMoves = false;
    if (most > 0 && thought->situation.phase >= context.ParamInt(kBigMovesPhase)) {
        if (memory.bigTargetMoves <= 0) {
            const int least = std::clamp(static_cast<int>(context.ParamInt(kBigMovesMin)), 1, most);
            memory.bigTargetMoves =
                std::min(most, least + static_cast<int>(context.Random() * static_cast<float>(most - least + 1)));
        }
        byMoves = memory.movesSinceBig >= memory.bigTargetMoves;
    }
    return crossed > memory.bigServed || byMoves ? Status::Success : Status::Failure;
}

// ---- 技を実行：表の 1 行を出し、終わるまで走る。コンボは表（コンボ先・コンボ確率）のとおりにこの節がつなぐ。 ----
// 親の Selector の order が random のとき、score（重み）に比例した確率で選ばれる。

enum : uint32_t { kMoveName, kMovePick };
constexpr ParamDesc kMoveParams[] = {
    {"move", ValueType::Text, "技（表の行の名前）", 0.0, "", false, nullptr,
     "技の表（Data/Boss の CSV）の「ボス行動」の名前をそのまま書く。"},
    {"pick", ValueType::Text, "選び方", 0.0, "neutral", false, "neutral|interrupt|always|rotate|big",
     "neutral：中立の技選び（距離重みで重みを付ける）。interrupt：連続攻撃への割り込み。"
     "always：重みを付けず、発生条件を満たせば出す。"
     "rotate：always と同じだが、直前の技を続けず、最近の技はときどき見送る（ボスの項目「偏り防止」）。"
     "big：大技。距離重みで選び、始まると「大技の番」を済ませる。"},
};

enum class PickMode { Neutral, Interrupt, Always, Rotate, Big };

PickMode ModeOf(std::string_view text) {
    return text == "interrupt" ? PickMode::Interrupt
           : text == "always"  ? PickMode::Always
           : text == "rotate"  ? PickMode::Rotate
           : text == "big"     ? PickMode::Big
                               : PickMode::Neutral;
}

const char* ModeName(PickMode mode) {
    return mode == PickMode::Interrupt ? "interrupt"
           : mode == PickMode::Always  ? "always"
           : mode == PickMode::Rotate  ? "rotate"
           : mode == PickMode::Big     ? "big"
                                       : "neutral";
}

float WeightOf(PickMode mode, const BossThought& thought, int row) {
    switch (mode) {
    case PickMode::Neutral: return BossSelection::NeutralWeight(thought.boss, row, thought.situation);
    case PickMode::Interrupt:
        return BossSelection::InterruptWeight(thought.boss, row, thought.situation,
                                              thought.moment == BossBrainMoment::Recovery);
    case PickMode::Big: return BossSelection::BigWeight(thought.boss, row, thought.situation);
    case PickMode::Rotate:
        return BossSelection::CanPerform(thought.boss, row, thought.situation) &&
                       !BossSelection::SkipsForVariety(thought.boss, row)
                   ? 1.0f
                   : 0.0f;
    default: return BossSelection::CanPerform(thought.boss, row, thought.situation) ? 1.0f : 0.0f;
    }
}

// 節に書いた名前の行。表に無い名前は、名前ごとに一度だけ知らせる。
int RowOf(Boss& boss, std::string_view name) {
    const int row = BossRules::FindMove(boss, name);
    if (row >= 0 || !boss.tableLoaded)
        return row;
    BossBrainMemory& memory = boss.brain;
    const size_t key = std::hash<std::string_view>{}(name);
    const auto known = memory.unknownNames.begin() + static_cast<ptrdiff_t>(memory.unknownCount);
    if (std::find(memory.unknownNames.begin(), known, key) != known ||
        memory.unknownCount >= memory.unknownNames.size())
        return row;
    memory.unknownNames[memory.unknownCount++] = key;
    GameLog::WarnBounded<256>("Boss",
                              "行動ツリーの節が技「%.*s」を出そうとしましたが、技の表にその名前の行がありません",
                              static_cast<int>(name.size()), name.data());
    return row;
}

// 表では始動技なのに、いま選んだ技選びに節が無い行を知らせる（表を読むたびに一度）。
void WarnUncovered(BossThought& thought) {
    Boss& boss = thought.boss;
    if (boss.brain.coverageChecked)
        return;
    boss.brain.coverageChecked = true;
    for (int row = 0; row < std::min(64, BossRules::GetMoveCount(boss)); ++row) {
        const BossMove* move = BossRules::GetMove(boss, row);
        if (move->use != BossMoveUse::Start || ((boss.brain.scoredRows >> row) & 1u) != 0u ||
            !BossSelection::CanPerform(boss, row, thought.situation))
            continue;
        GameLog::WarnBounded<256>("Boss", "技「%s」は表では始動技ですが、行動ツリーの技選びに節が無いので選ばれません",
                                  move->name.c_str());
    }
}

struct MoveState {
    // 何連目か（0 が始動）。
    int32_t chain;
    float fraction;
    bool requested;
    // コンボでつないだ技の名前（編集器に出す）。
    char label[32];
};

// 頼めた時は true。頼めなかった時は、すぐ前の「反応の間隔」が通った分を取り消す（ほかの枝の技を反応として数えない）。
bool RequestRow(BossThought& thought, PickMode mode, int row, bool& continues, float& weight) {
    Boss& boss = thought.boss;
    bool requested = false;
    // 攻撃中が終わった tick は、走っている節がコンボを決める。新しく始まる節は技を出せない。
    if (row >= 0 && thought.moment != BossBrainMoment::ActFinished) {
        weight = WeightOf(mode, thought, row);
        // 後隙を切り上げて出す技が、いまの技のコンボ先なら、コンボの続きとして数える。
        continues = thought.moment == BossBrainMoment::Recovery && BossSelection::IsComboOfCurrent(boss, row);
        requested = weight > 0.0f && BossRules::RequestMove(boss, row, continues);
    }
    if (!requested)
        BossReactionNodes::NoteFailed(thought);
    return requested;
}

Status RequestFirst(INodeContext& context, MoveState& run, BossThought& thought) {
    Boss& boss = thought.boss;
    const std::string_view name = context.ParamText(kMoveName);
    const PickMode mode = ModeOf(context.ParamText(kMovePick));
    bool continues = false;
    float weight = 0.0f;
    const int row = RowOf(boss, name);
    if (!RequestRow(thought, mode, row, continues, weight))
        return Status::Failure;
    if (mode == PickMode::Big)
        boss.brain.bigPending = row;
    run.requested = true;
    if (mode == PickMode::Neutral)
        WarnUncovered(thought);
    if (mode == PickMode::Interrupt && thought.pressureArmed) {
        BossSelection::UsePressure(boss, thought.pressureCooldown);
        thought.pressureArmed = false;
    }
    // 反応の枝の技は why=reaction と枝の名前（反応の間隔の「名前」）を出す。調整の時にどの枝が出たかを見る。
    const bool reaction = thought.reactionArmed;
    char branch[80]{};
    if (reaction)
        std::snprintf(branch, sizeof(branch), " branch=%s", thought.reactionLabel);
    BossReactionNodes::NoteStarted(thought);
    GameLog::InfoBounded<384>(
        "Boss",
        "Pick tick=%llu move=%.*s why=%s from=%s continues=%d dist=%.3f weight=%.5f last=%d moveHits=%d "
        "phase=%d%s",
        static_cast<unsigned long long>(boss.tick), static_cast<int>(name.size()), name.data(),
        reaction ? "reaction" : ModeName(mode),
        thought.moment == BossBrainMoment::Recovery  ? "recovery"
        : thought.moment == BossBrainMoment::Walking ? "walk"
                                                     : "idle",
        static_cast<int>(continues), static_cast<double>(thought.situation.distance), static_cast<double>(weight),
        boss.brain.lastStarted, boss.brain.moveHits, thought.situation.phase, branch);
    return Status::Running;
}

Status TickMove(INodeContext& context, void* state, void* user) noexcept {
    BossThought* thought = ThoughtOf(user);
    if (thought == nullptr)
        return Status::Failure;
    Boss& boss = thought->boss;
    auto& run = *static_cast<MoveState*>(state);
    if (!run.requested)
        return RequestFirst(context, run, *thought);
    // 頼んだ技（とそのコンボ）が終わった。気絶などで打ち切られた時もここへ来る。
    if (BossRules::GetState(boss) != BossState::Act)
        return Status::Success;
    if (thought->moment == BossBrainMoment::ActFinished) {
        const float roll = context.Random();
        const int next = BossSelection::PickCombo(boss, thought->situation, roll, context.Random());
        if (next >= 0 && BossRules::RequestMove(boss, next, true)) {
            const BossMove* move = BossRules::GetMove(boss, next);
            ++run.chain;
            run.fraction = static_cast<float>(run.chain + 1) / static_cast<float>(std::max(1, boss.comboMaxChain));
            BossBehaviorNodes::CopyText(run.label, sizeof(run.label), move->name);
            GameLog::InfoBounded<224>("Boss", "Combo tick=%llu to=%s chain=%d roll=%.3f",
                                      static_cast<unsigned long long>(boss.tick), move->name.c_str(), run.chain,
                                      static_cast<double>(roll));
        }
        return Status::Running;
    }
    return thought->moment == BossBrainMoment::Recovery && thought->recoveryDone ? Status::Success : Status::Running;
}

float ScoreMove(INodeContext& context, void* user) noexcept {
    BossThought* thought = ThoughtOf(user);
    if (thought == nullptr)
        return 0.0f;
    const int row = RowOf(thought->boss, context.ParamText(kMoveName));
    if (row < 0)
        return 0.0f;
    const PickMode mode = ModeOf(context.ParamText(kMovePick));
    if (mode == PickMode::Neutral && row < 64)
        thought->boss.brain.scoredRows |= uint64_t{1} << row;
    return WeightOf(mode, *thought, row);
}

bool MoveProgress(INodeContext&, const void* state, void*, NodeProgress& out) noexcept {
    const auto& run = *static_cast<const MoveState*>(state);
    if (!run.requested || run.chain <= 0)
        return false;
    out.fraction = std::clamp(run.fraction, 0.0f, 1.0f);
    std::snprintf(out.text, sizeof(out.text), "コンボ %d: ", run.chain);
    const size_t used = std::strlen(out.text);
    BossBehaviorNodes::CopyText(out.text + used, sizeof(out.text) - used, run.label);
    return true;
}

} // namespace

void BossBehaviorNodes::CopyText(char* target, size_t capacity, std::string_view text) {
    size_t length = std::min(text.size(), capacity - 1);
    while (length > 0 && length < text.size() && (static_cast<unsigned char>(text[length]) & 0xC0u) == 0x80u)
        --length;
    std::memcpy(target, text.data(), length);
    target[length] = '\0';
}

std::shared_ptr<BossBehaviorNodes> BossBehaviorNodes::Acquire() {
    // 節の種類の名前はプロセスで 1 つしか登録できないので、システムが何個あっても 1 つの登録を分け合う。
    static std::weak_ptr<BossBehaviorNodes> shared;
    std::shared_ptr<BossBehaviorNodes> nodes = shared.lock();
    if (nodes == nullptr) {
        nodes = std::shared_ptr<BossBehaviorNodes>(new BossBehaviorNodes());
        if (!nodes->Register())
            return nullptr;
        shared = nodes;
    }
    return nodes;
}

bool BossBehaviorNodes::Register() {
    api_ = FindBehaviorApi();
    if (api_ == nullptr)
        return false;

    NodeTypeDesc wait{};
    wait.kind = NodeKind::Action;
    wait.typeName = "Project_TD2_2.BossWait";
    wait.displayName = "待ち（横歩き）";
    wait.category = kCategory;
    wait.description = "行動の間の待ち。最小〜最大 F のどれかだけ待って成功する。待つ間、ボスはプレイヤーを見たまま"
                       "横に歩く（歩く速さはボスの「移動の速さ」）。";
    wait.params = kWaitParams;
    wait.paramCount = static_cast<uint32_t>(std::size(kWaitParams));
    wait.stateSize = sizeof(WaitState);
    wait.start = &StartWait;
    wait.tick = &TickWait;
    wait.progress = &WaitProgress;
    wait.user = this;

    NodeTypeDesc move{};
    move.kind = NodeKind::Action;
    move.typeName = "Project_TD2_2.BossMove";
    move.displayName = "技を実行";
    move.category = kCategory;
    move.description = "技の表の 1 行を出し、後隙が終わるまで走る。コンボ先があれば、表のコンボ確率でつなぐ。"
                       "出せない技（実行器がまだ動かせない・発生条件を満たさない）は失敗する。親の Selector の "
                       "Order が random なら、選び方に応じた重みに比例した確率で選ばれる。";
    move.params = kMoveParams;
    move.paramCount = static_cast<uint32_t>(std::size(kMoveParams));
    move.stateSize = sizeof(MoveState);
    move.tick = &TickMove;
    move.score = &ScoreMove;
    move.progress = &MoveProgress;
    move.user = this;

    NodeTypeDesc pressured{};
    pressured.kind = NodeKind::Condition;
    pressured.typeName = "Project_TD2_2.BossPressured";
    pressured.displayName = "連続攻撃された";
    pressured.category = kCategory;
    pressured.description = "決めた時間のうちに決めた回数だけ当てられていれば成功する（待機中と後隙の間だけ）。"
                            "この後ろで「技を実行（選び方 interrupt）」が始まると、反応の間隔が過ぎるまで成功しない。";
    pressured.params = kPressuredParams;
    pressured.paramCount = static_cast<uint32_t>(std::size(kPressuredParams));
    pressured.tick = &TickPressured;
    pressured.user = this;

    NodeTypeDesc situation{};
    situation.kind = NodeKind::Condition;
    situation.typeName = "Project_TD2_2.BossSituation";
    situation.displayName = "フェーズ・HP";
    situation.category = kCategory;
    situation.description = "いまのフェーズが「フェーズ（以上）」以上で、HP が「HP（以下）」以下なら成功する。"
                            "技ごとの発生条件は技の表の列が決めるので、ここは木の枝を切り替えるのに使う。";
    situation.params = kSituationParams;
    situation.paramCount = static_cast<uint32_t>(std::size(kSituationParams));
    situation.tick = &TickSituation;
    situation.user = this;

    NodeTypeDesc big{};
    big.kind = NodeKind::Condition;
    big.typeName = "Project_TD2_2.BossBigDue";
    big.displayName = "大技の番";
    big.category = kCategory;
    big.description = "HP が区切りを切った後の次の手か、決めた手数だけ攻撃した後に成功する（待機中と歩きの間だけ）。"
                      "後ろの「技を実行（選び方 big）」が始まると、その番は済む。";
    big.params = kBigParams;
    big.paramCount = static_cast<uint32_t>(std::size(kBigParams));
    big.tick = &TickBigDue;
    big.user = this;

    return registration_.Register(big) && registration_.Register(wait) && registration_.Register(move) && registration_.Register(pressured) &&
           registration_.Register(situation) && BossReactionNodes::Register(registration_, this);
}

TickOutcome BossBehaviorNodes::Think(BossThought& thought, HIKARI::GameProjectObjectHandle object, float deltaSeconds) {
    thought_ = &thought;
    const TickOutcome outcome = api_->tickObject(object, deltaSeconds, nullptr);
    thought_ = nullptr;
    return outcome;
}

void BossBehaviorNodes::CopyLastError(char* buffer, uint32_t capacity) const {
    if (capacity > 0 && api_->copyLastError(buffer, capacity) == 0)
        buffer[0] = '\0';
}

} // namespace Project_TD2_2
