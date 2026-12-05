// エンジンの外のシェーダーは、公開の層（HIKARI/）のヘッダーしか include できない。ポスト効果の入口は
// HIKARI/PostEffect.hlsli 1 つ（b0 の共通の値と、入力の構造体が入っている）。
#include "HIKARI/PostEffect.hlsli"

Texture2D<float4> gSceneTex : register(t0);
// s0 は必ず使う（使わないとコンパイラが外し、ポスト効果の契約「b0・t0・s0 が要る」を満たさず、実行時に効果が断られる。
// 取り込みは通るので気付きにくい）。
SamplerState gLinearClamp : register(s0);

// ヒョウタンの吸い込みの全画面の効果（Action Post。露出済みのシーン線形 HDR のまま返す。ブルームの前）。
// 吸っている間：画が口へわずかに寄る。口のまわり（芯の半径の内）は動かさず（ヒョウタンと手を引き伸ばさない）、寄りは
//   山の半径で最大、外の半径で 0。寄りの大きい所にだけ、わずかな色ずれ。画面の縁は少し暗く、色を少し落とす。
// 呑み込んだ瞬間：屈折の輪が、外から口へすぼまる（外へ広がる衝撃の輪の逆。吸い込まれたと読める）。一拍の間、寄りと
//   色ずれが短く強まる。噛んだ瞬間は、輪を出さない小さな一拍。
// 光らせない・明るくしない・渦の線は描かない（霧と口のエフェクトの見え方を崩さない）。
// gUser の置き場所（AbsorbLens.hposteffect の params と同じ。8 と 9 は GourdScreenFx が毎フレーム送る）：
//  8: x 寄り（0〜。斬撃を引き込む間は 1 を超える）、y 一拍（0〜1）、z・w 口の UV（画面の外も取る）
//  9: x 輪の半径（画面の高さを 1）、y 輪の強さ（0〜1）、z 息づかいの波（-1〜1）
// 10: x 寄りの量（画面の高さを 1。寄り 1 の山の所で）、
//     y 芯の半径、z 山の半径、w 外の半径（どれも口から、画面の高さを 1）
// 11: x 色ずれ（1080p の画素。寄り 1 の山の所で）、y 縁の減光、z 減光の始まり（画面の中心 0〜隅 1）、w 縁の色落とし
// 12: x 一拍の寄りの量（画面の高さを 1。輪の山と、一拍 1 の寄りの山の所で）、y 輪の幅（画面の高さを 1）、
//     z 一拍の色ずれ（1080p の画素）、w 息づかいの幅（寄りに対する割合）

// 色ずれの画素数の基準の画面の高さ。
static const float kReferenceHeight = 1080.0f;
// 画面の縁からこの幅（UV）の内で、寄りと色ずれを 0 へ絞る（縁の外の画を取りに行くと、縁の画素が筋に伸びる）。
static const float kBorderFade = 0.08f;

// 明るさ（Rec.709 の重み）。
float Luma(float3 color)
{
    return color.r * 0.2126f + color.g * 0.7152f + color.b * 0.0722f;
}

float4 main(HikariPostEffectInput input) : SV_TARGET
{
    const float4 scene = gSceneTex.SampleLevel(gLinearClamp, input.uv, 0.0f);
    const float hold = max(gUser[8].x, 0.0f);
    const float gulp = max(gUser[8].y, 0.0f);
    const float ring = max(gUser[9].y, 0.0f);
    if (hold <= 0.0f && gulp <= 0.0f && ring <= 0.0f)
        return scene;

    // 口からの向きと距離は、画面の高さを 1 とした正方形の座標で測る（輪と寄りを、横長の画面でも円にする）。
    const float2 resolution = max(float2(gResolutionX, gResolutionY), 1.0f.xx);
    const float2 aspect = float2(resolution.x / resolution.y, 1.0f);
    const float2 offset = (input.uv - gUser[8].zw) * aspect;
    const float dist = length(offset);
    const float2 outward = dist > 1.0e-4f ? offset / dist : 0.0f.xx;

    // 吸っている間の寄りの形：芯の内は 0 → 山で 1 → 外の半径で 0。
    const float core = max(gUser[10].y, 0.0f);
    const float peak = max(gUser[10].z, core + 1.0e-3f);
    const float outer = max(gUser[10].w, peak + 1.0e-3f);
    const float lens = smoothstep(core, peak, dist) * (1.0f - smoothstep(peak, outer, dist));
    const float breath = 1.0f + saturate(gUser[12].w) * clamp(gUser[9].z, -1.0f, 1.0f);

    // すぼまる輪：半径の所を山にした帯。芯の内へ入った分は消す（口へ着いた輪が、口のまわりを引き伸ばさない）。
    const float width = max(gUser[12].y, 1.0e-3f);
    const float band = (dist - max(gUser[9].x, 0.0f)) / width;
    const float wave = ring * exp(-band * band) * smoothstep(core, core + width, dist);

    // 外の画を取って来る（画は口へ寄って見える）。
    const float2 toBorder = min(input.uv, 1.0f - input.uv);
    const float inside = saturate(min(toBorder.x, toBorder.y) / kBorderFade);
    const float pulse = gulp * lens + wave;
    const float push = (max(gUser[10].x, 0.0f) * hold * breath * lens + max(gUser[12].x, 0.0f) * pulse) * inside;
    const float2 warpedUv = input.uv + outward / aspect * push;
    // 色ずれ：赤をさらに外、青を内から取る。
    const float shiftPixels =
        (max(gUser[11].x, 0.0f) * saturate(hold) * lens + max(gUser[12].z, 0.0f) * pulse) * inside;
    const float2 split = outward / aspect * (shiftPixels / kReferenceHeight);
    float3 color;
    color.r = gSceneTex.SampleLevel(gLinearClamp, warpedUv + split, 0.0f).r;
    color.g = gSceneTex.SampleLevel(gLinearClamp, warpedUv, 0.0f).g;
    color.b = gSceneTex.SampleLevel(gLinearClamp, warpedUv - split, 0.0f).b;
    color = max(color, 0.0f);

    // 画面の縁（画面の中心から測る）：少し暗くし、色を少し落とす。吸っている間の寄りにだけ合わせる。
    const float edge = saturate(length((input.uv - 0.5f) * aspect) / (0.5f * length(aspect)));
    const float start = saturate(gUser[11].z);
    const float rim = saturate(hold) * smoothstep(start, max(start + 1.0e-3f, 1.0f), edge);
    const float grey = Luma(color);
    color = lerp(color, grey.xxx, saturate(gUser[11].w) * rim) * (1.0f - saturate(gUser[11].y) * rim);
    return float4(color, scene.a);
}
