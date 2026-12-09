#include "BossVisuals.h"

#include <algorithm>
#include <array>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/FluidView.h"
#include "HIKARI/Project/VfxView.h"
#include "BossFireOrb.h"
#include "BossMath.h"
#include "BossPose.h"
#include "BossRules.h"
#include "BossVfx.h"
#include "../BossBody/BossAnimBody.h"
#include "../Burn/BurnField.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "../Common/FieldValues.h"

namespace Project_TD2_2 {
namespace {

using namespace BossMath;
using namespace BossVfx;

// 剣先の霞・ナイフの尾の入力。lit は剣が燃えている間（霞を炎の色にする）。
HIKARI::GameProjectVfxParameterOverrides Parameters(const Boss& boss, float amount, float ember, bool lit = false) {
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kAmountInput, amount);
    VfxParameters::SetFloat(parameters, kEmberInput, lit ? ember : 0.0f);
    VfxParameters::SetFloat(parameters, kMistInput, lit ? 0.0f : ember);
    VfxParameters::SetColor(parameters, kColorInput, lit ? ToGP(boss.bladeLitColor) : ToGP(boss.hazeColor));
    return parameters;
}

// 通り抜けない時（wavePassThrough が偽）、当たった斬撃は当たった tick に終わる（active が落ちる）。砕けさせる見た目の
// ために、当たって終わった斬撃も探す（枠は次の斬撃が新しい id で使うまで、終わった時のデータを持っている）。
// 通り抜ける時は、当たった斬撃も飛距離の端まで飛んでから終わるので、終わったら探さない（struck は残ったままなので、
// 探すと刃が飛距離の端に止まったまま、霧を出し続ける）。
const BossWave* FindWave(const Boss& boss, uint64_t id) {
    for (const auto& wave : boss.waves) {
        const bool shown = wave.active || (wave.struck && !boss.wavePassThrough);
        if (shown && !wave.knife && !wave.ring && wave.id == id)
            return &wave;
    }
    return nullptr;
}

// 飛んでいる・引き込まれているナイフ（霧の弾）を探す。消えた後は見つからない。
const BossWave* FindKnife(const Boss& boss, uint64_t id) {
    for (const auto& wave : boss.waves) {
        if (wave.active && wave.knife && wave.id == id)
            return &wave;
    }
    return nullptr;
}

// 描画のフレームでの刃の位置。規則は固定 tick で進めるので、前の tick の位置との間を alpha で補う：tick の位置のまま
// 置くと、描画と tick の数が合わないフレームで刃の進みが 1 tick ぶんと 2 tick ぶんを行き来し、刃ががたついて、速い
// フレームは流体の域が瞬間移動と見なす（霧が域に付いて行き、流れが更新されない）。飛んでいる刃はまっすぐ一定の速さで
// 進むので、前の tick の位置は、飛ぶ向きへ 1 tick ぶん戻した所（放った tick は、進んだ分だけ）。
Vec3 DrawnPosition(const BossWave& wave, float alpha) {
    const float back = 1.0f - std::clamp(alpha, 0.0f, 1.0f);
    if (wave.captured)
        return Lerp(wave.position, wave.previousPosition, back);
    if (!wave.active)
        return wave.position;
    return Sub(wave.position, Mul(wave.direction, std::min(wave.travelled, wave.speed * back / kFramesPerSecond)));
}

// 引き込みの尾：捕まった刃に付いて行き、刃の幅に沿って、通った所に光の粒を残す。amount は出す量（入り切ったら 0）。
void UpdateTrail(HIKARI::WorldView& world, Boss& boss, BossSlashEffect& effect, float amount) {
    if (!boss.absorbTrailEffect.IsSet() || (!effect.trail.IsValid() && !(amount > 0.0f)))
        return;
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetColor(parameters, kColorInput,
                            effect.trailFire ? ToGP(boss.absorbTrailFireColor) : ToGP(boss.absorbTrailMistColor));
    VfxParameters::SetFloat(parameters, kAmountInput, amount);
    // 資産は幅 1 m の刃で作ってある（粒は局所 Y＝刃の幅に沿って生まれる）：刃の向きに合わせ、根の拡大を、
    // いまの刃の幅(m) にする（一様に。一様でない拡大は、粒の板まで伸ばして針にする）。細りながら口へ寄る刃の跡が、
    // 口へすぼまる光の面になる。
    const HIKARI::GameProjectTransform transform =
        Placed(effect.position, std::max(0.05f, effect.scale * boss.slashEffectWidth), effect.rotation);
    StartOrSend(world, effect.trail, VfxPlayback::Reference(boss.absorbTrailEffect), transform, parameters);
}

// 飛ぶ斬撃の本体：斬撃 1 つにつき、自前の流体域を持つ三日月の霧のエフェクトを 1 つ飛ばす。
// そのフレームは止めた流体域も枠を占めるので、空きがなければ次のフレームに再生する。
template <class Effect, size_t Count>
Effect* FindEmptyOrStop(HIKARI::WorldView& world, std::array<Effect, Count>& effects) {
    Effect* oldest = nullptr;
    for (Effect& effect : effects) {
        if (!effect.handle.IsValid())
            return &effect;
        if (oldest == nullptr || effect.flying < oldest->flying ||
            (effect.flying == oldest->flying && effect.travelled > oldest->travelled))
            oldest = &effect;
    }
    StopHandle(world, oldest->handle);
    *oldest = {};
    return nullptr;
}

void FollowWave(HIKARI::WorldView& world, Boss& boss, BossSlashEffect& effect, const BossWave& wave, float alpha) {
    effect.position = DrawnPosition(wave, alpha);
    effect.scale = wave.width / std::max(0.01f, boss.slashEffectWidth);
    effect.travelled = wave.travelled;
    if (wave.captured) {
        // 吸い込みに捕まった：規則が口へ引き込む位置・向き・幅へ、根ごと付いて行く（域も一緒に動く）。刃の霧は
        // 弱めて出し続け（すぐ止めると何も見えなくなる）、幅のほかの向きを細くして、筋になって入るように見せる。
        // 域の中の霧は捕まった時の幅のまま残るので、資産の「翼を消す箱」（Wing Eat。刃の両端のすぐ外から外側を覆う、
        // 吸収だけの源）が働く（SlashParameters の eat）：源は根の大きさで縮むので、刃が細るのに合わせて箱の内側の面が
        // 中心へ寄り、残った翼を端から消していく。入りきった後は、口の所で短く消える（元の速さで後ろへ飛んで行かない。
        // 域に残った霧は、資産の「Swallow Clear」が消す：残したままエフェクトを止めると、域ごと 1 フレームで消える）。
        const float progress = Share(wave.pullFrame, wave.pullFrames);
        // 噛まれた瞬間：刃の光の層を一度膨らませる。
        if (!effect.captured)
            effect.bite = boss.absorbBiteGlow;
        effect.captured = true;
        effect.velocity = {};
        effect.rotation = BasisRotation(wave.direction, wave.across);
        // 霧の源は、入りきる時に 0 になるように絞っていく（終わりまで出し続けると、端の霧が口へ届く前に補われる）。
        effect.fly = boss.absorbPullFly * (1.0f - progress);
        effect.pinch = Lerp(1.0f, boss.absorbPullPinch, progress);
        effect.trailFire = wave.fire;
        UpdateTrail(world, boss, effect, 1.0f);
    }
    // 通り抜ける斬撃（wavePassThrough）は、当たっても砕かずにそのまま飛ばす。
    if (wave.struck && !effect.struck && !boss.wavePassThrough) {
        // 刃がプレイヤーの後ろのカメラを覆わないよう、当たった所で勢いを落として散らす。
        effect.struck = true;
        Shatter(boss, effect, boss.slashHitFadeSeconds);
    }
}

bool FadeOut(HIKARI::WorldView& world, Boss& boss, BossSlashEffect& effect, float seconds) {
    // 斬撃が消えた：刃を出すのをやめ、残った霧が消えるまで同じ速さで飛ばしてから止める（域ごと急に消さない）。
    if (effect.flying) {
        effect.flying = false;
        effect.fadeSeconds = effect.captured ? boss.absorbPullFadeSeconds : boss.slashFadeSeconds;
    }
    effect.fadeSeconds -= seconds;
    if (effect.fadeSeconds <= 0.0f) {
        StopHandle(world, effect.handle);
        StopHandle(world, effect.trail);
        effect = {};
        return false;
    }
    effect.position = Add(effect.position, Mul(effect.velocity, seconds));
    // 入り切った後の尾：出すのをやめ、残った粒が消えるのを待つ。
    UpdateTrail(world, boss, effect, 0.0f);
    return true;
}

// 刃の芯の線と、面に貼った平らな層の明るさ：芯の線（Blade Core・Edge Hard）は飛ぶ向き（資産の局所 +X）を軸に
// カメラへ向く帯なので、その軸を正面から見ると 1 本の線に潰れ、加算で白い筋になって画面を貫く。描画のカメラから
// 刃の中心への視線と飛ぶ向きの間の角度が slashEdgeOnHideDegrees 以下で 0、slashEdgeOnFullDegrees 以上で 1。
// カメラが読めない時は 1。
float SlashFace(HIKARI::WorldView& world, const Boss& boss, const BossSlashEffect& effect) {
    HIKARI::GameProjectCameraPose camera{};
    if (!world.GetCamera().GetRenderedPose(camera))
        return 1.0f;
    const Vec3 view = Sub(effect.position, camera.eye);
    if (Length(view) < 0.001f)
        return 1.0f;
    const Vec3 axis = Rotate(effect.rotation, {1.0f, 0.0f, 0.0f});
    const float angle = std::atan2(Length(Cross(view, axis)), std::fabs(Dot(view, axis))) / kRadiansPerDegree;
    const float hide = boss.slashEdgeOnHideDegrees;
    const float full = std::max(hide + 0.01f, boss.slashEdgeOnFullDegrees);
    return VectorMath::Smoothstep((angle - hide) / (full - hide));
}

void SpawnSlashEffects(HIKARI::WorldView& world, Boss& boss, float alpha) {
    if (!boss.slashEffect.IsSet())
        return;
    for (size_t i = 0; i < boss.waves.size(); ++i) {
        const BossWave& wave = boss.waves[i];
        // waveVfxId は「この斬撃にはもうエフェクトを出した」の印（1 つの斬撃に出すのは 1 回だけ）。
        // 霞の輪（回し蹴り）は斬撃のエフェクトを使わない（UpdateRing が見せる）。
        if (!wave.active || wave.knife || wave.ring || boss.fx.waveVfxId[i] == wave.id)
            continue;
        BossSlashEffect* slot = FindEmptyOrStop(world, boss.fx.slashEffects);
        if (slot == nullptr)
            break;
        boss.fx.waveVfxId[i] = wave.id;
        *slot = {};
        slot->waveId = wave.id;
        slot->flying = true;
        slot->position = DrawnPosition(wave, alpha);
        slot->velocity = Mul(wave.direction, wave.speed);
        slot->rotation = BasisRotation(wave.direction, wave.across);
        slot->scale = wave.width / std::max(0.01f, boss.slashEffectWidth);
        slot->face = SlashFace(world, boss, *slot);
        StartSlash(world, *slot, SlashAsset(boss, wave.fire), static_cast<uint32_t>(wave.id));
    }
}

void UpdateSlashes(HIKARI::WorldView& world, Boss& boss, float seconds, float alpha) {
    const auto vfx = world.GetVfx();
    for (auto& effect : boss.fx.slashEffects) {
        if (!effect.handle.IsValid())
            continue;
        if (!vfx.IsActive(effect.handle)) {
            StopHandle(world, effect.trail);
            effect = {};
            continue;
        }
        const BossWave* wave = effect.flying ? FindWave(boss, effect.waveId) : nullptr;
        if (wave != nullptr)
            FollowWave(world, boss, effect, *wave, alpha);
        else if (!FadeOut(world, boss, effect, seconds))
            continue;
        if (!effect.flying)
            effect.glow = std::max(0.0f, effect.glow - seconds / std::max(0.001f, boss.slashGlowFadeSeconds));
        effect.bite =
            std::max(0.0f, effect.bite - boss.absorbBiteGlow * seconds / std::max(0.001f, boss.absorbBiteGlowSeconds));
        effect.impactSeconds = std::max(0.0f, effect.impactSeconds - seconds);
        effect.face = SlashFace(world, boss, effect);
        SendSlash(world, effect);
    }
    SpawnSlashEffects(world, boss, alpha);
}

// 回し蹴りの霞の輪：広がる炎の輪のエフェクトを 1 つ出し、輪の半径に合わせて根の大きさを変える。
// 輪が消えたら燃料を止め、炎が消えるまで待ってから止める（域ごと急に消さない）。
void UpdateRing(HIKARI::WorldView& world, Boss& boss, float seconds) {
    if (boss.fx.ringVfx.IsValid() && !world.GetVfx().IsActive(boss.fx.ringVfx))
        boss.fx.ringVfx = {};
    const BossWave* ring = nullptr;
    for (const auto& wave : boss.waves) {
        if (wave.active && wave.ring && !wave.lite)
            ring = &wave;
    }
    if (ring != nullptr && ring->id != boss.fx.ringVfxId && !!boss.ringEffect.IsSet()) {
        // 前の輪が残っていたら止め、次のフレームで出す（止めた域もそのフレームの間は流体域の数に入る）。
        if (boss.fx.ringVfx.IsValid()) {
            StopHandle(world, boss.fx.ringVfx);
            return;
        }
        boss.fx.ringVfxId = ring->id;
        boss.fx.ringFade = -1.0f;
        boss.fx.ringScale = ring->radius / std::max(0.01f, boss.ringEffectRadius);
        boss.fx.ringCenter = {ring->position.x, boss.ground.y + boss.ringHeight, ring->position.z};
        HIKARI::GameProjectVfxPlayRequest play{};
        // 火を残す輪（フェーズ 2）は炎の輪、ほかは霞の輪。炎爆の着弾の輪は、流体を持たない軽い版。
        const bool orbRing = ring->id == boss.fireOrb.ringId && !!boss.fireOrbRingEffect.IsSet();
        play.asset = orbRing                                       ? VfxPlayback::Reference(boss.fireOrbRingEffect)
                     : ring->fire && !!boss.ringFireEffect.IsSet() ? VfxPlayback::Reference(boss.ringFireEffect)
                                                                   : VfxPlayback::Reference(boss.ringEffect);
        play.transform = Placed(boss.fx.ringCenter, boss.fx.ringScale);
        play.randomSeed = static_cast<uint32_t>(ring->id);
        play.parameters = RingParameters(true, 1.0f);
        boss.fx.ringVfx = Start(world, play);
        boss.fx.ringFluid = !orbRing;
        return;
    }
    if (!boss.fx.ringVfx.IsValid())
        return;
    const bool flying = ring != nullptr && ring->id == boss.fx.ringVfxId;
    const float linger = std::max(boss.ringFadeSeconds, boss.ringSmokeSeconds);
    if (flying) {
        boss.fx.ringScale = ring->radius / std::max(0.01f, boss.ringEffectRadius);
    } else {
        if (boss.fx.ringFade < 0.0f)
            boss.fx.ringFade = linger;
        boss.fx.ringFade -= seconds;
        if (boss.fx.ringFade <= 0.0f) {
            StopHandle(world, boss.fx.ringVfx);
            return;
        }
    }
    // シェーダーの輪は、輪が消えたら ringFadeSeconds で明るさを 0 へ下げる。流体の霞・炎は自分で薄れるので、薄れ切るまで
    // （ringSmokeSeconds）エフェクトを残す：止めると域が中の煙ごと消え、残っている霞が 1 フレームで無くなる。
    const float glow =
        flying
            ? 1.0f
            : std::clamp((boss.fx.ringFade - (linger - boss.ringFadeSeconds)) / std::max(0.001f, boss.ringFadeSeconds),
                         0.0f, 1.0f);
    Send(world, boss.fx.ringVfx, Placed(boss.fx.ringCenter, boss.fx.ringScale), RingParameters(flying, glow));
}

// 炎爆の小さい火球の着弾の輪：輪ごとに、流体を持たない軽い輪のエフェクト（fireOrbRingEffect）を出して輪の半径に
// 合わせ、輪が消えたら UpdateRing と同じく明るさを下げてから止める。
void UpdateRainRings(HIKARI::WorldView& world, Boss& boss, float seconds) {
    const auto flyingRing = [&boss](uint64_t id) -> const BossWave* {
        for (const auto& wave : boss.waves) {
            if (wave.active && wave.ring && wave.lite && wave.id == id)
                return &wave;
        }
        return nullptr;
    };
    if (boss.fireOrbRingEffect.IsSet()) {
        for (const auto& wave : boss.waves) {
            if (!wave.active || !wave.ring || !wave.lite)
                continue;
            bool shown = false;
            for (const auto& ring : boss.fx.rainRings)
                shown = shown || (ring.handle.IsValid() && ring.id == wave.id);
            for (auto& ring : boss.fx.rainRings) {
                if (shown || ring.handle.IsValid())
                    continue;
                ring = {};
                ring.id = wave.id;
                ring.scale = wave.radius / std::max(0.01f, boss.ringEffectRadius);
                ring.center = {wave.position.x, boss.ground.y + boss.ringHeight, wave.position.z};
                HIKARI::GameProjectVfxPlayRequest play{};
                play.asset = VfxPlayback::Reference(boss.fireOrbRingEffect);
                play.transform = Placed(ring.center, ring.scale);
                play.randomSeed = static_cast<uint32_t>(wave.id);
                play.parameters = RingParameters(true, 1.0f);
                ring.handle = Start(world, play);
                shown = true;
            }
        }
    }
    const float linger = std::max(boss.ringFadeSeconds, boss.ringSmokeSeconds);
    for (auto& ring : boss.fx.rainRings) {
        if (!ring.handle.IsValid())
            continue;
        if (!world.GetVfx().IsActive(ring.handle)) {
            ring = {};
            continue;
        }
        const BossWave* wave = flyingRing(ring.id);
        if (wave != nullptr) {
            ring.scale = wave->radius / std::max(0.01f, boss.ringEffectRadius);
        } else {
            if (ring.fade < 0.0f)
                ring.fade = linger;
            ring.fade -= seconds;
            if (ring.fade <= 0.0f) {
                StopHandle(world, ring.handle);
                ring = {};
                continue;
            }
        }
        const float glow =
            wave != nullptr
                ? 1.0f
                : std::clamp((ring.fade - (linger - boss.ringFadeSeconds)) / std::max(0.001f, boss.ringFadeSeconds),
                             0.0f, 1.0f);
        Send(world, ring.handle, Placed(ring.center, ring.scale), RingParameters(wave != nullptr, glow));
    }
}

// 叩きつけの爆発：範囲爆発の叩きつけは、見えている左手の真下の地面から出す（骨格の体が出ていなければ足元）。
// 火の剣気が狙った所で爆ぜる時は、その真下の地面から小さく出す。剣が燃えている技は火、ほかは霞。再生は覚えておき、域が
// 消えるまで流体域の枠に数える（GetFluidDomainDemand）。
void PlayBurst(HIKARI::WorldView& world, Boss& boss, const BossBody* look, const BossBlast& blast) {
    const auto asset = blast.fire || !boss.burstMistEffect.IsSet() ? VfxPlayback::Reference(boss.burstEffect)
                                                                   : VfxPlayback::Reference(boss.burstMistEffect);
    if (asset.IsEmpty())
        return;
    Vec3 at{blast.position.x, boss.ground.y, blast.position.z};
    if (blast.atHand && look != nullptr && look->anim.leftHandSeen)
        at = {look->anim.leftHandWorld.x, boss.ground.y, look->anim.leftHandWorld.z};
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = asset;
    play.transform = Placed(at, blast.burstScale);
    play.loopMode = HIKARI::GameProjectVfxLoopMode::OneShot;
    boss.fx.burstVfx[boss.fx.burstCursor++ % boss.fx.burstVfx.size()] = Start(world, play);
}

// 当たった所の爆発の光（一度きりのエフェクト。入力は無い）。
void PlayBlasts(HIKARI::WorldView& world, Boss& boss, const BossBody* look) {
    for (auto& handle : boss.fx.burstVfx) {
        if (handle.IsValid() && !world.GetVfx().IsActive(handle))
            handle = {};
    }
    for (auto& blast : boss.blasts) {
        if (!blast.effectPending)
            continue;
        blast.effectPending = false;
        if (blast.burst) {
            PlayBurst(world, boss, look, blast);
            continue;
        }
        if (blast.rain) {
            // 炎爆の着弾：芯の火球（場の火の域）と、地面から立つ着弾の爆発のエフェクト（流体を持たない）。
            if (blast.scale > 0.0f)
                BurnFieldAccess::AddBlast(world, blast.position, boss.hitBlastRadius * blast.scale, BurnBlastKind::Hit);
            if (boss.fireRainImpactEffect.IsSet() && blast.effectScale > 0.0f)
                (void)VfxPlayback::PlayOneShot(world, boss.fireRainImpactEffect,
                                               {blast.position.x, boss.ground.y, blast.position.z}, blast.effectScale);
            continue;
        }
        if (blast.detonate) {
            // 引爆：芯の火球（場の火の域）と、地面から立つ引爆の爆発のエフェクト。
            if (blast.scale > 0.0f)
                BurnFieldAccess::AddBlast(world, blast.position, boss.hitBlastRadius * blast.scale, BurnBlastKind::Hit);
            const auto asset = blast.detonateLite && !!boss.detonateEffectLite.IsSet()
                                   ? VfxPlayback::Reference(boss.detonateEffectLite)
                                   : VfxPlayback::Reference(boss.detonateEffect);
            if (!asset.IsEmpty() && blast.effectScale > 0.0f)
                (void)VfxPlayback::PlayOneShot(world, asset, {blast.position.x, boss.ground.y, blast.position.z},
                                               blast.effectScale);
            continue;
        }
        if (blast.playerHit && blast.fire) {
            // 火がプレイヤーに当たった：火球と光の輪は出さない。攻撃の向きへ体を突き抜ける炎（場の火の域の流体）と、
            // 同じ向きへ飛ぶ火花を出す。
            BurnFieldAccess::AddJet(world, blast.position, blast.direction, blast.scale);
            HIKARI::GameProjectVfxPlayRequest sparks{};
            sparks.asset = VfxPlayback::Reference(boss.fireHitEffect);
            sparks.transform = Placed(blast.position, blast.scale,
                                      BasisRotation(blast.direction, Cross({0.0f, 1.0f, 0.0f}, blast.direction)));
            sparks.loopMode = HIKARI::GameProjectVfxLoopMode::OneShot;
            Start(world, sparks);
            continue;
        }
        // 塊そのものは流体で出す：剣が燃えている技で当てた所は場の火の域の火球、ほかは場の霧へ弾ける霞の塊。
        BurnFieldAccess::AddBlast(world, blast.position, boss.hitBlastRadius * blast.scale,
                                  blast.fire ? BurnBlastKind::Hit : BurnBlastKind::Smoke);
        // その上に重ねるエフェクト（当たった所は光・衝撃の輪・火花）。
        const auto asset = !blast.fire && !!boss.mistBlastEffect.IsSet() ? VfxPlayback::Reference(boss.mistBlastEffect)
                                                                         : VfxPlayback::Reference(boss.blastEffect);
        if (!asset.IsEmpty())
            (void)VfxPlayback::PlayOneShot(world, asset, blast.position, blast.scale);
    }
}

HIKARI::GameProjectVfxParameterOverrides MistShotParameters(const BossMistShotEffect& shot) {
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kFlyInput, shot.fly);
    VfxParameters::SetFloat(parameters, kGlowInput, shot.glow);
    return parameters;
}

// 霧の弾の本体を 1 発ぶん出す。出せたら true。枠が無い時は、消えかけ（無ければ一番遠くまで飛んだもの）を
// 止めて false（止めた域もそのフレームの間は流体域の数に入るので、次のフレームにもう一度試す）。
bool StartMistShot(HIKARI::WorldView& world, Boss& boss, const BossWave& wave) {
    BossMistShotEffect* slot = FindEmptyOrStop(world, boss.fx.mistShots);
    if (slot == nullptr)
        return false;
    *slot = {};
    slot->waveId = wave.id;
    slot->flying = true;
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = VfxPlayback::Reference(boss.mistShotEffect);
    play.transform = Placed(wave.position, boss.mistShotScale, BasisRotation(wave.direction, wave.across));
    play.randomSeed = static_cast<uint32_t>(wave.id);
    play.parameters = MistShotParameters(*slot);
    slot->handle = StartMoving(world, play, Mul(wave.direction, wave.speed));
    return true;
}

// 出ている霧の弾の本体を進める。飛んでいる間はエフェクト側の速度に任せる（何も送らない）。弾が消えた・吸い込みに
// 捕まったら、その場に止めて煙を出すのをやめ、尾が消えるのを待ってから止める。捕まった弾を口へ引き寄せない：域は
// 後ろへ長い細い筒で、尾の煙は世界に残る作りなので、筒を横へ動かすと、尾が筒の面で平らに切れる（域は根の大きさでは
// 縮まない）。口へ入る様子は、噛んだ所へ走る線と呑み込みの手応えが見せる。
void UpdateMistShots(HIKARI::WorldView& world, Boss& boss, float seconds) {
    const auto vfx = world.GetVfx();
    for (auto& shot : boss.fx.mistShots) {
        if (!shot.handle.IsValid())
            continue;
        if (!vfx.IsActive(shot.handle)) {
            shot = {};
            continue;
        }
        const BossWave* wave = shot.flying ? FindKnife(boss, shot.waveId) : nullptr;
        if (wave != nullptr && !wave->captured) {
            shot.travelled = wave->travelled;
            continue;
        }
        if (shot.flying) {
            shot.flying = false;
            shot.fly = 0.0f;
            shot.fadeSeconds = boss.mistShotFadeSeconds;
            (void)vfx.SetVelocity(shot.handle, {});
        }
        shot.fadeSeconds -= seconds;
        if (shot.fadeSeconds <= 0.0f) {
            StopHandle(world, shot.handle);
            shot = {};
            continue;
        }
        shot.glow = std::max(0.0f, shot.glow - seconds / std::max(0.001f, boss.mistShotGlowFadeSeconds));
        // 入力だけを送る：根は、速度を止めた所から動かさない（位置を送り直すと、域が 1 フレームで跳ねて尾がずれる）。
        HIKARI::GameProjectVfxUpdateRequest update{};
        update.updateParameters = 1u;
        update.parameters = MistShotParameters(shot);
        (void)vfx.Update(shot.handle, update);
    }
}

// ナイフ：刃と光点のエフェクトを飛ばし、尾は場の霧へ霞を入れるエフェクトで出す。どちらもエフェクト側の速度で進める。
// 霧の弾（knifeMistBullet）で、本体のエフェクト（mistShotEffect）がある時は、それを 1 発に 1 つ飛ばす（上の 2
// つは出さない）。
void UpdateKnives(HIKARI::WorldView& world, Boss& boss, float alpha) {
    for (size_t i = 0; i < boss.waves.size(); ++i) {
        const BossWave& wave = boss.waves[i];
        auto& tailHandle = boss.fx.waveVfx[i];
        auto& knife = boss.fx.knifeVfx[i];
        // 枠がナイフでなくなった（描画の間に斬撃が同じ枠を取り、waveVfxId を先に書き換えた時も）なら止める。
        if (!wave.active || !wave.knife || boss.fx.waveVfxId[i] != wave.id) {
            StopHandle(world, tailHandle);
            StopHandle(world, knife);
        }
        if (wave.active && wave.knife && wave.captured && boss.fx.waveVfxId[i] == wave.id) {
            // 吸い込みに捕まった：尾の霞を止め、刃を口へ向けて曲げ、細くしながら引き込む（規則の位置へ
            // 毎フレーム置く）。
            StopHandle(world, tailHandle);
            if (knife.IsValid()) {
                const float progress = Share(wave.pullFrame, wave.pullFrames);
                const float scale = Lerp(1.0f, std::clamp(boss.absorbPullEndScale, 0.01f, 1.0f), progress);
                const auto vfx = world.GetVfx();
                HIKARI::GameProjectVfxUpdateRequest update{};
                update.updateTransform = 1u;
                update.transform = Placed(Lerp(wave.previousPosition, wave.position, std::clamp(alpha, 0.0f, 1.0f)),
                                          scale, BasisRotation(wave.direction, wave.across));
                if (vfx.SetVelocity(knife, {}))
                    (void)vfx.Update(knife, update);
            }
            continue;
        }
        if (!wave.active || !wave.knife || boss.fx.waveVfxId[i] == wave.id)
            continue;
        // 霧の弾（knifeMistBullet）：刃と尾を出さず、本体のエフェクトを 1 発に 1 つ飛ばす（枠が空かなければ次の
        // フレームに）。
        if (boss.knifeMistBullet) {
            if (!boss.mistShotEffect.IsSet() || StartMistShot(world, boss, wave))
                boss.fx.waveVfxId[i] = wave.id;
            continue;
        }
        boss.fx.waveVfxId[i] = wave.id;
        const Vec3 velocity = Mul(wave.direction, wave.speed);
        HIKARI::GameProjectVfxPlayRequest tail{};
        tail.asset = VfxPlayback::Reference(boss.swordEffect);
        tail.transform = Placed(wave.position, 1.0f);
        tail.parameters = Parameters(boss, boss.knifeEffectAmount, 0.0f);
        tailHandle = StartMoving(world, tail, velocity);
        // 刃のエフェクトには入力が無い（霞の尾の入力を渡すと、知らない入力として再生を断られる）。
        HIKARI::GameProjectVfxPlayRequest blade{};
        blade.asset = VfxPlayback::Reference(boss.knifeEffect);
        blade.transform = Placed(wave.position, 1.0f, BasisRotation(wave.direction, wave.across));
        knife = StartMoving(world, blade, velocity);
    }
}

// 刀が燃え始めた拍だけ、小さな火球を剣先に置く。
void UpdateIgniteFlash(HIKARI::WorldView& world, Boss& boss, BossPhaseShift* phaseShift, bool lit) {
    // フェーズの変わり目の演出で刀が初めて灯る時（閃光・飛ばした時）は火球を出さない：刀身の火は演出が灯し、
    // 飛ばした時は規則の剣先（構え直す前の所）に火球が残って燃えて見える。
    const bool byShift = lit && phaseShift != nullptr && phaseShift->state.beat != BossShiftBeat::None &&
                         !boss.phaseTwoLookPending && !phaseShift->state.bladeLitSeen;
    if (byShift)
        phaseShift->state.bladeLitSeen = true;
    if (lit && !boss.fx.bladeWasLit && boss.igniteFlashRadius > 0.0f && !byShift) {
        const BossSwordPoints sword = boss.fx.swordSmoke
                                          ? BossSwordPoints{boss.fx.swordInner, boss.fx.swordInner, boss.fx.swordOuter}
                                          : BossPose::SwordPoints(boss, boss.swordPose);
        BurnFieldAccess::AddBlast(world, sword.outer, boss.igniteFlashRadius, BurnBlastKind::Hit);
    }
    boss.fx.bladeWasLit = lit;
}

// 剣先の霞：構えでは剣先に集まり、振っている間は剣先が弧を描く（動く注入は通った線に沿って広がる）。
void UpdateSwordHaze(HIKARI::WorldView& world, Boss& boss, const BossBody* look, BossPhaseShift* phaseShift) {
    const bool swinging = boss.fx.swordSmoke;
    const bool kamae = boss.glintFrames > 0 && boss.state == BossState::Act;
    // 火を残す技の間は、前隙の最初から剣が燃えている（技を出す前の 1 枚の画面で見分けられる）。
    const bool lit = BossRules::IsBladeLit(boss);
    UpdateIgniteFlash(world, boss, phaseShift, lit);
    // 骨格の体が出ている間は、剣先の霞と光（光の玉）は出さない：刀身の全長に付く刀光・燃える刀身・輪郭の光
    // （BossBodyAccents）が刀を見せるので、剣先だけが光ると不自然。
    if (BossAnimBody::Showing(look) || (!swinging && !kamae && !lit)) {
        StopHandle(world, boss.fx.swordVfx);
        return;
    }
    const auto sword = BossPose::SwordPoints(boss, boss.swordPose);
    const Vec3 position = swinging ? boss.fx.swordOuter : sword.outer;
    float amount = swinging ? boss.swordEffectAmount : boss.kamaeEffectAmount;
    float ember = lit        ? std::max(boss.bladeLitEmber, boss.swordEmberScale)
                  : swinging ? boss.swordEmberScale
                             : boss.kamaeEmberScale;
    // 規則の剣先に炎色の煙を足すと、何もない空中に塊や弧が浮くため、光だけにする。
    if (lit)
        amount = 0.0f;
    StartOrSend(world, boss.fx.swordVfx, VfxPlayback::Reference(boss.swordEffect), Placed(position, 1.0f),
                Parameters(boss, amount, ember, lit));
}

// 初めて出す時に資産を読み込むので、その描画フレームが 100 ms 以上止まる（無頭で炎爆の着弾の輪の軽い版が 2 フレーム）。
// 場のシーンが参照していない（項目の既定値だけで決まる）流体なしのエフェクトを、最初の描画フレームに場の下で小さく
// 出してすぐ止め、読み込みを開始の時に済ませる。流体を持つものは域を作るので入れない。
void WarmUp(HIKARI::WorldView& world, Boss& boss) {
    if (boss.fx.warmed)
        return;
    boss.fx.warmed = true;
    const HIKARI::VfxAsset* assets[] = {
        &boss.fireOrbEffect,        &boss.fireOrbRingEffect, &boss.detonateEffect,     &boss.detonateEffectLite,
        &boss.detonateFuseEffect,   &boss.spinPillarEffect,  &boss.fireRainBallEffect, &boss.fireRainImpactEffect,
        &boss.fireRainLaunchEffect, &boss.fireOrbFallEffect};
    const Vec3 under{boss.ground.x, boss.ground.y - 200.0f, boss.ground.z};
    for (const HIKARI::VfxAsset* asset : assets) {
        if (!asset->IsSet())
            continue;
        HIKARI::GameProjectVfxPlayRequest play{};
        play.asset = VfxPlayback::Reference(*asset);
        play.transform = Placed(under, 0.001f);
        auto handle = Start(world, play);
        StopHandle(world, handle);
    }
}

// 回転連撃の突き立て：刺した回数が増えた描画フレームに、刺した所の地面から火柱を 1 回出す（引爆の爆発の前触れ）。
void UpdateSpinPillar(HIKARI::WorldView& world, Boss& boss) {
    const BossSpinComboState& spin = boss.spinCombo;
    if (spin.plantCount == boss.fx.plantSeen)
        return;
    boss.fx.plantSeen = spin.plantCount;
    if (boss.spinPillarEffect.IsSet() && boss.spinPillarScale > 0.0f)
        (void)VfxPlayback::PlayOneShot(world, boss.spinPillarEffect, spin.plantPoint, boss.spinPillarScale);
}

// 導火の光が団に着いた後、残った光の筋が消えるのを待つ時間 (秒。筋の粒の寿命より長く)。
constexpr float kFuseLingerSeconds = 0.7f;

HIKARI::GameProjectVfxParameterOverrides FuseParameters(float amount) {
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kAmountInput, amount);
    return parameters;
}

// 新しい引爆が始まった：刺した所から遠い団から順に、向きが detonateFuseSpread 以上離れたものを選んで、導火の光を
// 割り当てる（引爆は刺した所からの距離の順に爆ぜるので、遠い団へ走る光は、途中の団が爆ぜる所を通って行く）。
void AssignFuses(HIKARI::WorldView& world, Boss& boss) {
    const BossDetonationState& det = boss.detonation;
    for (auto& fuse : boss.fx.fuses) {
        StopHandle(world, fuse.handle);
        fuse = {};
    }
    const int want = boss.detonateFuseEffect.IsSet() && boss.detonateFuseScale > 0.0f
                         ? std::clamp(boss.detonateFuseCount, 0, static_cast<int>(kBossFuseCapacity))
                         : 0;
    const int count = std::clamp(det.count, 0, static_cast<int>(kBossDetonationCapacity));
    std::array<int, kBossDetonationCapacity> order{};
    for (int i = 0; i < count; ++i)
        order[static_cast<size_t>(i)] = i;
    const auto reach = [&](int i) { return FlatLength(Sub(det.blasts[static_cast<size_t>(i)].center, det.origin)); };
    std::sort(order.begin(), order.begin() + count, [&](int a, int b) { return reach(a) > reach(b); });
    const float minCos = std::cos(std::clamp(boss.detonateFuseSpread, 0.0f, 180.0f) * kTau / 360.0f);
    std::array<Vec3, kBossFuseCapacity> picked{};
    int used = 0;
    for (int n = 0; n < count && used < want; ++n) {
        const int i = order[static_cast<size_t>(n)];
        const BossDetonationBlast& blast = det.blasts[static_cast<size_t>(i)];
        if (blast.plant || blast.done || reach(i) < boss.detonateFuseMinReach)
            continue;
        const Vec3 direction = FlatNormalize(Sub(blast.center, det.origin));
        bool apart = true;
        for (int k = 0; k < used && apart; ++k)
            apart = Dot(direction, picked[static_cast<size_t>(k)]) < minCos;
        if (!apart)
            continue;
        picked[static_cast<size_t>(used)] = direction;
        boss.fx.fuses[static_cast<size_t>(used)].blast = i;
        ++used;
    }
}

// 導火の光：割り当てた団へ、刺した所から地面の上を、爆ぜる tick に着く速さで走らせる（描画フレームの間も tick の
// 進みで補う）。爆ぜたら出すのをやめ、残った筋が消えてから止める。
void UpdateFuses(HIKARI::WorldView& world, Boss& boss, float seconds, float alpha) {
    const BossDetonationState& det = boss.detonation;
    if (det.running && det.startTick != boss.fx.fuseStart) {
        boss.fx.fuseStart = det.startTick;
        AssignFuses(world, boss);
    }
    const auto asset = VfxPlayback::Reference(boss.detonateFuseEffect);
    const float elapsed =
        (static_cast<float>(boss.tick - det.startTick) - 1.0f + std::clamp(alpha, 0.0f, 1.0f)) / kFramesPerSecond;
    for (auto& fuse : boss.fx.fuses) {
        if (fuse.blast >= 0) {
            const BossDetonationBlast& blast = det.blasts[static_cast<size_t>(fuse.blast)];
            if (!blast.done && boss.detonateFuseEffect.IsSet()) {
                const float u = std::clamp(elapsed / std::max(0.01f, blast.delaySeconds), 0.0f, 1.0f);
                fuse.position = Lerp(det.origin, blast.center, u);
                fuse.position.y = boss.ground.y;
                StartOrSend(world, fuse.handle, asset, Placed(fuse.position, boss.detonateFuseScale),
                            FuseParameters(1.0f));
                continue;
            }
            fuse.blast = -1;
            fuse.linger = kFuseLingerSeconds;
        }
        if (!fuse.handle.IsValid())
            continue;
        fuse.linger -= seconds;
        if (fuse.linger <= 0.0f)
            StopHandle(world, fuse.handle);
        else
            Send(world, fuse.handle, Placed(fuse.position, boss.detonateFuseScale), FuseParameters(0.0f));
    }
}

// 規則の tick から、描画フレームのいままでの F（小数。since は規則の出来事の tick）。
float FramesSince(const Boss& boss, uint64_t since, float alpha) {
    return std::max(0.0f, static_cast<float>(boss.tick - since) - 1.0f + std::clamp(alpha, 0.0f, 1.0f));
}

// 落ちる火球の根の向き：資産は根の X を進む向きにして作ってある（後ろへ伸びる炎の筋）。
Quat FallRotation(Vec3 from, Vec3 to) {
    const Vec3 along = Normalize(Sub(to, from), {0.0f, -1.0f, 0.0f});
    return BasisRotation(along, Cross({0.0f, 1.0f, 0.0f}, along));
}

// 炎爆の火の玉：掲げている間は左手の上（規則の位置）、空へ放った後は上る線の上（描画フレームの間を規則と同じ道筋で
// 補う）に火の玉のエフェクトを置き、大きさをいまの半径に合わせる。上りきったら止める（空に居て見えない）。叩き落とすと、
// 落ちる火球の姿（後ろへ炎の筋を引く）で、落ちて来る線の上に置く。着弾したら止める（着弾の爆発が引き継ぐ）。放った瞬間は、
// 放した所に光を出す。
void UpdateFireOrb(HIKARI::WorldView& world, Boss& boss, float alpha) {
    const BossFireOrbState& orb = boss.fireOrb;
    if (orb.launchCount != boss.fx.fireLaunchSeen) {
        boss.fx.fireLaunchSeen = orb.launchCount;
        if (boss.fireRainLaunchEffect.IsSet() && boss.fireRainLaunchScale > 0.0f)
            (void)VfxPlayback::PlayOneShot(world, boss.fireRainLaunchEffect, orb.launchFrom,
                                           orb.radius * boss.fireRainLaunchScale);
    }
    const bool rain = orb.stage == BossFireOrbStage::Rain && !orb.landed;
    const float rising = FramesSince(boss, orb.launchTick, alpha);
    const bool up = rain && !orb.plunging && rising < static_cast<float>(orb.riseFrames);
    const float scale = orb.radius * boss.fireOrbEffectScale;
    if ((orb.stage == BossFireOrbStage::Held || up) && boss.fireOrbEffect.IsSet() && scale > 0.0f)
        StartOrSend(world, boss.fx.fireOrbVfx, VfxPlayback::Reference(boss.fireOrbEffect),
                    Placed(up ? BossFireOrb::RisePoint(orb, rising) : orb.position, scale), {});
    else
        StopHandle(world, boss.fx.fireOrbVfx);

    // 落ちる間は専用の資産（小さい火球の写しで、炎の筋を玉のすぐ後ろに置き、炎の尾を玉に付いて行かせたもの）。
    // 小さい火球の資産のままで大きくすると、玉の後ろに置いた筋や、世界に残る炎の尾が玉から離れて二つに見える。
    const float fallScale = orb.radius * boss.fireOrbFallEffectScale;
    if (!rain || !orb.plunging || !boss.fireOrbFallEffect.IsSet() || fallScale <= 0.0f) {
        StopHandle(world, boss.fx.fireOrbFallVfx);
        return;
    }
    StartOrSend(world, boss.fx.fireOrbFallVfx, VfxPlayback::Reference(boss.fireOrbFallEffect),
                Placed(BossFireOrb::PlungePoint(orb, FramesSince(boss, orb.throwTick, alpha)), fallScale,
                       FallRotation(orb.from, orb.to)),
                {});
}

// 炎爆の降っている小さい火球：規則の枠ごとに、空に現れたら落ちる火球のエフェクトを出して落ちる線の上（描画フレームの
// 間を規則と同じ道筋で補う）に置き、着弾したら止める（尾の粒は世界に残って消える。着弾の爆発が引き継ぐ）。現れた瞬間は、
// その所に小さい光を出す。
void UpdateFireRain(HIKARI::WorldView& world, Boss& boss, float alpha) {
    const BossFireOrbState& orb = boss.fireOrb;
    const float scale = boss.fireRainBallRadius * boss.fireRainBallEffectScale;
    const bool show = boss.fireRainBallEffect.IsSet() && scale > 0.0f;
    for (size_t i = 0; i < orb.balls.size(); ++i) {
        const BossFireRainBall& ball = orb.balls[i];
        auto& handle = boss.fx.fireRainVfx[i];
        const bool live = orb.stage == BossFireOrbStage::Rain && ball.active;
        // 枠が次の火球に替わった・着弾した：前の火球のエフェクトを止める。
        if (handle.IsValid() && (!live || !show || boss.fx.fireRainSerial[i] != ball.serial)) {
            StopHandle(world, handle);
            boss.fx.fireRainSerial[i] = 0;
        }
        if (!live)
            continue;
        if (ball.serial > boss.fx.fireBallSeen) {
            boss.fx.fireBallSeen = ball.serial;
            if (boss.fireRainLaunchEffect.IsSet() && boss.fireRainPopScale > 0.0f)
                (void)VfxPlayback::PlayOneShot(world, boss.fireRainLaunchEffect, ball.from,
                                               orb.radius * boss.fireRainPopScale);
        }
        if (!show)
            continue;
        const Vec3 at = BossFireOrb::BallPoint(ball, FramesSince(boss, ball.bornTick, alpha));
        boss.fx.fireRainSerial[i] = ball.serial;
        StartOrSend(world, handle, VfxPlayback::Reference(boss.fireRainBallEffect),
                    Placed(at, scale, FallRotation(ball.from, ball.to)), {});
    }
}

} // namespace

size_t BossVisuals::GetFluidDomainDemand(const Boss& boss, const BossBody* look) {
    size_t live = boss.fx.ringVfx.IsValid() && boss.fx.ringFluid ? 1 : 0;
    for (const auto& effect : boss.fx.slashEffects)
        live += effect.handle.IsValid() ? 1 : 0;
    size_t bursts = 0;
    for (const auto& handle : boss.fx.burstVfx)
        bursts += handle.IsValid() ? 1 : 0;
    // 霧の弾の本体も、1 発が流体域を 1 つ使う（爆発と同じく、斬撃の枠の上限とは別に数える）。
    for (const auto& shot : boss.fx.mistShots)
        bursts += shot.handle.IsValid() ? 1 : 0;
    // 剣を振っている間は、振り抜いた瞬間に出す斬撃の分を先に取っておく（出すフレームに枠が空いているように）。
    // 回し蹴りも、炎の輪を出す前（前隙・攻撃中）から先に取っておく。
    const BossMove* move = BossRules::GetMove(boss, boss.move);
    const bool kicking = boss.state == BossState::Act && move != nullptr && move->type == BossMoveType::Kick &&
                         !boss.fx.ringVfx.IsValid();
    // 胴の煙と、刀にまとう霧・燃える刀身の流体の炎は、出し続ける域なので、斬撃の枠の上限とは別に数える。
    return std::min(kBossSlashEffectCapacity + 1, live + (boss.fx.swordSmoke ? 1 : 0) + (kicking ? 1 : 0)) + bursts +
           (look != nullptr && look->state.smokeVfx.IsValid() ? 1 : 0) +
           (look != nullptr && look->state.accents.bladeFireVfx.IsValid() ? 1 : 0) +
           (look != nullptr && look->state.accents.bladeMistVfx.IsValid() ? 1 : 0) +
           (look != nullptr && look->state.accents.gatherVfx.IsValid() ? 1 : 0);
}

void BossVisuals::Update(HIKARI::WorldView& world, Boss& boss, const BossBody* look, BossPhaseShift* phaseShift,
                         float seconds, float alpha) {
    WarmUp(world, boss);
    UpdateSlashes(world, boss, seconds, alpha);
    UpdateRing(world, boss, seconds);
    UpdateRainRings(world, boss, seconds);
    PlayBlasts(world, boss, look);
    UpdateKnives(world, boss, alpha);
    UpdateMistShots(world, boss, seconds);
    UpdateSwordHaze(world, boss, look, phaseShift);
    UpdateFireOrb(world, boss, alpha);
    UpdateFireRain(world, boss, alpha);
    UpdateSpinPillar(world, boss);
    UpdateFuses(world, boss, seconds, alpha);
}

void BossVisuals::Stop(HIKARI::WorldView& world, Boss& boss) {
    for (auto& handle : boss.fx.waveVfx)
        StopHandle(world, handle);
    for (auto& handle : boss.fx.knifeVfx)
        StopHandle(world, handle);
    for (auto& shot : boss.fx.mistShots) {
        StopHandle(world, shot.handle);
        shot = {};
    }
    StopHandle(world, boss.fx.ringVfx);
    boss.fx.ringVfxId = 0;
    for (auto& ring : boss.fx.rainRings) {
        StopHandle(world, ring.handle);
        ring = {};
    }
    for (auto& handle : boss.fx.burstVfx)
        StopHandle(world, handle);
    for (auto& effect : boss.fx.slashEffects) {
        StopHandle(world, effect.handle);
        effect = {};
    }
    StopHandle(world, boss.fx.swordVfx);
    StopHandle(world, boss.fx.fireOrbVfx);
    StopHandle(world, boss.fx.fireOrbFallVfx);
    for (auto& handle : boss.fx.fireRainVfx)
        StopHandle(world, handle);
    boss.fx.fireRainSerial = {};
    for (auto& fuse : boss.fx.fuses) {
        StopHandle(world, fuse.handle);
        fuse = {};
    }
}

} // namespace Project_TD2_2
