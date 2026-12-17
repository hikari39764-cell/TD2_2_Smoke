// エンジンの外のシェーダーは、公開の層（HIKARI/）のヘッダーしか include できない。ポスト効果の入口は
// HIKARI/PostEffect.hlsli 1 つ（b0 の共通の値と、入力の構造体、ハッシュの関数が入っている）。
#include "HIKARI/PostEffect.hlsli"

Texture2D<float4> gSceneTex : register(t0);
// s0 は必ず使う（使わないとコンパイラが外し、ポスト効果の契約「b0・t0・s0 が要る」を満たさず、実行時に効果が断られる）。
SamplerState gLinearClamp : register(s0);

// 大蛇の技を受けた時の全画面の効果（Action Post。露出済みのシーン線形 HDR のまま返す。ブルームの前）。何を受けたかで、
// 出す物の割合を変える（SerpentStrikeFx が毎フレーム送る）。線や光の円盤は描かず、写っている画だけを動かす・焼く・沈める。
//  流れ：中心（打った頭・落ちた所）から外へ流れる放射状のぼかし。
//  引きずり：打たれた向きへ、画ごと引きずられるぼかし（突進にはねられる）。
//  揺らぎ：画が左右に割れて震える（しびれ）。
//  輪：中心から広がる空気の歪み（爆ぜた風圧）。
//  衝撃の一枚：画を明暗 2 つに割った静止画のような 1〜3 フレーム。
//  焼け：画ぜんたいの露出が一瞬飛ぶ。そのあと暗く沈み、色が抜ける。
//  縁：画面の縁が、技の色（火・影・雷）で締まる。
// gUser の置き場所（SerpentStrike.hposteffect の params と同じ）：
//  0: x 流れ（0〜1）、y・z 中心の UV、w 流れの長さ（中心までの距離に対する割合、流れ 1 で）
//  1: x・y 引きずりの向き（画面の高さを 1 とした座標。下が正。長さ 1）、z 引きずりの長さ（画面の高さを 1）、w 色ずれ（1080p の画素）
//  2: x 暗さ（0〜1）、y 縁（0〜1）、z 縁の始まり（画面の中心 0〜隅 1）、w 色落とし（0〜1）
//  3: x・y・z 縁の色（表示の色）、w 揺らぎ（1080p の画素）
//  4: x 焼け（露出の持ち上げ。0〜）、y 衝撃の一枚（0〜1）、z 明暗の境（露出済みの線形）、w 明暗の硬さ
//  5: x・y・z 焼けの色、w 焼けの届く半径（中心から。画面の高さを 1。離れるほど弱い）
//  6: x 輪の半径（画面の高さを 1）、y 輪の強さ（0〜）、z 輪の幅、w 輪の歪みの量（画面の高さを 1）
//  7: x 衝撃の一枚の白の明るさ、y 黒の明るさ、z 流れの掛からない半径（中心から。画面の高さを 1）
//  8: x・y 守る所（プレイヤー）の UV、z 守る半径（画面の高さを 1）、w 守る割合（0〜1。守る所は、ぼかさず・割らず・暗くしない）

static const float kReferenceHeight = 1080.0f;
// 画面の縁からこの幅（UV）の内で、ずらしを 0 へ絞る（縁の外の画を取りに行くと、縁の画素が筋に伸びる）。
static const float kBorderFade = 0.06f;
// ぼかしの取り出しの数。
static const int kTaps = 12;
// 揺らぎの速さ（1 秒の回数）と、横の帯の細かさ（画面の高さを 1）。
static const float kTremorRate = 23.0f;
static const float kTremorBands = 7.0f;

// 明るさ（Rec.709 の重み）。
float Luma(float3 color)
{
    return color.r * 0.2126f + color.g * 0.7152f + color.b * 0.0722f;
}

float4 main(HikariPostEffectInput input) : SV_TARGET
{
    const float4 scene = gSceneTex.SampleLevel(gLinearClamp, input.uv, 0.0f);
    const float2 resolution = max(float2(gResolutionX, gResolutionY), 1.0f.xx);
    const float2 aspect = float2(resolution.x / resolution.y, 1.0f);
    const float2 center = gUser[0].yz;
    const float2 offset = (input.uv - center) * aspect;
    const float dist = length(offset);
    const float2 outward = dist > 1.0e-4f ? offset / dist : 0.0f.xx;
    const float2 toBorder = min(input.uv, 1.0f - input.uv);
    const float inside = saturate(min(toBorder.x, toBorder.y) / kBorderFade);

    // 守り：プレイヤーのまわりは、技を受けた瞬間も澄ませておく（何をされて、どこにいるかが見えるように）。
    const float guardRadius = max(gUser[8].z, 1.0e-3f);
    const float guardDistance = length((input.uv - gUser[8].xy) * aspect);
    const float open = 1.0f - saturate(gUser[8].w) * (1.0f - smoothstep(guardRadius * 0.55f, guardRadius, guardDistance));

    // 輪：広がる歪みの帯（内の画を取って来る＝外へ押される）。
    const float ringWidth = max(gUser[6].z, 1.0e-3f);
    const float band = (dist - max(gUser[6].x, 0.0f)) / ringWidth;
    const float ring = max(gUser[6].y, 0.0f) * exp(-band * band);
    float2 uv = input.uv - outward / aspect * (ring * max(gUser[6].w, 0.0f) * inside);

    // 揺らぎ：横の帯ごとに少しずつ違う速さで、画を左右へ割る。
    const float tremor = max(gUser[3].w, 0.0f) / kReferenceHeight;
    const float lane = floor(input.uv.y * kTremorBands);
    const float jolt = sin(gTime * kTremorRate * 6.2831853f + HikariHash12(float2(lane, 5.3f)) * 6.2831853f);
    const float2 split2 = float2(tremor * (0.6f + 0.4f * jolt), 0.0f) / aspect * (inside * open);

    // 流れと引きずり：どちらも、画素から並べて取って平均する。
    const float flow = saturate(gUser[0].x) * smoothstep(gUser[7].z, gUser[7].z + 0.45f, dist) * open;
    const float2 streak = (center - uv) * (max(gUser[0].w, 0.0f) * flow);
    const float2 drag = gUser[1].xy / aspect * (max(gUser[1].z, 0.0f) * open);
    const float jitter = HikariInterleavedGradientNoise(input.position.xy, 0u);
    const float2 chroma = outward / aspect * (max(gUser[1].w, 0.0f) / kReferenceHeight * saturate(dist * 1.6f) * inside * open);
    float3 sum = 0.0f.xxx;
    float weight = 0.0f;
    [unroll]
    for (int i = 0; i < kTaps; ++i)
    {
        const float t = (float(i) + jitter) / float(kTaps);
        // 引きずりは、打たれた向きと逆へ尾を引く（頭が濃く、尾が薄い）。
        const float2 at = uv + streak * t - drag * t;
        const float w = 1.0f - 0.65f * t;
        const float2 side = (i & 1) == 0 ? split2 : -split2;
        sum += w * float3(gSceneTex.SampleLevel(gLinearClamp, at + chroma + side, 0.0f).r,
                          gSceneTex.SampleLevel(gLinearClamp, at + side, 0.0f).g,
                          gSceneTex.SampleLevel(gLinearClamp, at - chroma + side, 0.0f).b);
        weight += w;
    }
    float3 color = max(sum / weight, 0.0f);

    // 焼け：中心に近いほど強い、露出の持ち上げ（掛け算。暗い物は暗いまま）。
    const float burn = max(gUser[4].x, 0.0f);
    const float reach = max(gUser[5].w, 1.0e-3f);
    color *= 1.0f + burn * (0.35f + 0.65f * exp(-dist * dist / (reach * reach))) * max(gUser[5].xyz, 0.0f);

    // 沈み：色が抜けて、画ぜんたいが暗くなる。
    const float grey = Luma(color);
    color = lerp(color, grey.xxx, saturate(gUser[2].w) * open) * (1.0f - saturate(gUser[2].x) * open);

    // 縁：画面の縁から、技の色で締まる（暗くしながら、色を少し残す）。
    const float2 centered = (input.uv - 0.5f) * aspect;
    const float edge = saturate(length(centered) / (0.5f * length(aspect)));
    const float rimStart = saturate(gUser[2].z);
    const float rim = saturate(gUser[2].y) * smoothstep(rimStart, max(rimStart + 1.0e-3f, 1.0f), edge);
    const float3 tint = pow(saturate(gUser[3].xyz), max(gDisplayGamma, 0.01f)) * max(gDisplayToScene, 1.0e-6f);
    color = lerp(color, Luma(color) * 0.25f + tint * 0.35f, rim);

    // 衝撃の一枚：明るさで 2 つに割る。
    const float frame = saturate(gUser[4].y);
    [branch]
    if (frame > 0.0f)
    {
        const float pivot = max(gUser[4].z, 1.0e-4f);
        const float level = saturate(0.5f + (log2(max(Luma(color), 1.0e-5f)) - log2(pivot)) * max(gUser[4].w, 0.0f));
        color = lerp(color, lerp(gUser[7].y, gUser[7].x, level).xxx, frame);
    }
    return float4(color, scene.a);
}
