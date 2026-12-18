// エンジンの外のシェーダーは、公開の層（HIKARI/）のヘッダーしか include できない。ポスト効果の入口は
// HIKARI/PostEffect.hlsli 1 つ（b0 の共通の値と、入力の構造体、ハッシュの関数が入っている）。
#include "HIKARI/PostEffect.hlsli"

Texture2D<float4> gSceneTex : register(t0);
// s0 は必ず使う（使わないとコンパイラが外し、ポスト効果の契約「b0・t0・s0 が要る」を満たさず、実行時に効果が断られる）。
SamplerState gLinearClamp : register(s0);

// 目覚めたひょうたんの全画面の効果（Action Post。露出済みのシーン線形 HDR のまま返す。ブルームの前）。粒子を出さずに、
// ひょうたんが変わったことを画面で見せる。
//  寄り：画が口へ寄る（溜めの間・目覚めのカットで吸い込む間）。縁は少し暗く、色を少し落とす。
//  陽炎：口のまわりと上の画が、熱で揺らぐ（目覚めている間ずっと。溜めで強まる）。
//  輪：口から外へ広がる屈折の輪（撃った瞬間・目覚めた瞬間）。負の強さなら、外から口へすぼまる輪（吸い込む拍）。
//  沈み：口から離れた画が暗く沈み、色が冷える（演出で光が集まる間。光の届く所だけが残る）。
//  閃き：口のまわりの画が、一瞬だけ明るく、青緑に寄る（掛け算。暗い物は暗いまま。光の円盤は描かない）。
//  流れ：口から外へ流れる、短い放射状のぼかし（砲の圧）。
//  命中の輪：もう 1 つの中心（当たった所）から広がる屈折の輪。
//  命中の一枚：当たった瞬間の 1〜3 フレームだけ、画を明暗 2 つに割る（止めと重なって、静止画のように打撃を刻む）。
//  命中の流れ・寄り・色ずれ：当たった所から外へ画が弾け、すぐ戻る。
//  命中の押し：当たった瞬間、当たった所から離れた画を暗く沈める（爆発が浮いて、重く見える）。
//  内の光：ひょうたんの画素だけ（面の分類 SurfaceFeatureMask。GourdAwakenFx がひょうたんの模型へ kGourdGroup を付ける）が、
//   内から青緑に灯る（提灯のように、殻を透けて、ゆっくり昇るまだらな光）。まわりへの滲みは、後のブルームに任せる。
// gUser の置き場所（GourdAwaken.hposteffect の params と同じ。0、3 の x、4 の x・w、7〜10 は GourdAwakenFx が毎フレーム送る）：
//  0: x 命中の一枚（0〜1）、y 命中の流れ（0〜1）、z 命中の色ずれ（1080p の画素）、w 命中の寄り（画が当たった所へ寄る割合）
//  1: x 一枚の明暗の境（露出済みの線形）、y 明暗の硬さ、z 白の明るさ、w 黒の明るさ
//  2: x 命中の流れの長さ（当たった所までの距離に対する割合、流れ 1 で）、y 流れの掛からない半径（画面の高さを 1）、
//     z 命中の輪の幅、w 命中の輪の歪みの量（どちらも画面の高さを 1）
//  3: x 沈み（0〜1）、y 沈まない半径（口から、画面の高さを 1）、z 沈みで暗くする割合、w 沈みで色を落とす割合
//  4: x 命中の押し（0〜1）、y 押しの掛からない・閃きの届く半径（当たった所から、画面の高さを 1）、z 押しで暗くする割合、
//     w 命中の閃き（0〜。当たった所のまわりの画を、閃きの色で明るくする。胴への命中は弱く、頭への命中は強く）
//  5: x・y・z 内の光の色（表示の色）、w 縁の明るさ（輪郭の近くを明るくする割合）
//  6: x 内の光の明るさ（内の光 1 で、表示の白の何倍か）、y まだらの細かさ（ひょうたんの半径を 1）、z まだらの昇る速さ、
//     w ゆらぎの深さ（0〜1）
//  7: x 内の光（0〜）、y・z ひょうたんの中心の UV、w ひょうたんの半径（画面の高さを 1）
//  8: x 寄り（0〜）、y 陽炎（0〜）、z・w 口の UV（画面の外も取る）
//  9: x 輪の半径（画面の高さを 1）、y 輪の強さ（正：広がる、負：すぼまる）、z 閃き（0〜）、w 流れ（0〜1）
// 10: x・y 命中の中心の UV、z 命中の輪の半径、w 命中の輪の強さ
// 11: x 寄りの量（画面の高さを 1。寄り 1 の山の所で）、y 芯の半径、z 山の半径、w 外の半径（口から、画面の高さを 1）
// 12: x 輪の押しの量（画面の高さを 1）、y 輪の幅、z 色ずれ（1080p の画素）、w 陽炎の半径（口から、画面の高さを 1）
// 13: x 陽炎の揺れの幅（画面の高さを 1）、y 揺れの細かさ、z 昇る速さ、w 上への伸び（半径に対する倍率）
// 14: x・y・z 閃きの色、w 閃きの届く半径（口から、画面の高さを 1）
// 15: x 閃きの明るさ（閃き 1 の口の所で足す割合）、y 縁の減光と色落とし（寄り 1 の隅で）、
//     z 流れの長さ（口までの距離に対する割合、流れ 1 で）、w 流れの掛からない半径（口から）

// 色ずれの画素数の基準の画面の高さ。
static const float kReferenceHeight = 1080.0f;
// 画面の縁からこの幅（UV）の内で、ずらしを 0 へ絞る（縁の外の画を取りに行くと、縁の画素が筋に伸びる）。
static const float kBorderFade = 0.08f;
// 流れの取り出しの数。
static const int kBlurTaps = 12;
// 縁の減光の始まり（画面の中心 0〜隅 1）と、減光に対する色落としの割合。
static const float kRimStart = 0.5f;
static const float kRimDesaturate = 0.6f;
// ひょうたんの模型に付ける面の分類（GourdAwakenFx.cpp の kGourdPostGroup と同じ）。
static const uint kGourdGroup = 1u << 4u;
// 内の光を調べる範囲（ひょうたんの半径を 1。中心からこれより外の画素は、分類を読まない）。
static const float kAuraReach = 2.6f;
// 縁からの深さを測る点の数と、測る距離（ひょうたんの半径を 1）。
static const int kAuraTaps = 12;
static const float kAuraEdgeReach = 0.3f;
// 殻の陰影を残す割合（0 で、どこも同じ明るさで灯る）。
static const float kAuraShade = 0.45f;
// 内の光の染め：染まり切る早さ、染めた時の明るさの持ち上げ、暗い所にも乗せる色の下駄（白に対する割合）、真ん中に足す光の割合。
static const float kAuraDye = 1.4f;
static const float kAuraDyeLift = 1.0f;
static const float kAuraDyeFloor = 0.012f;
// 染まり切る割合の上限（殻の元の色を残す）。
static const float kAuraDyeMax = 0.62f;
static const float kAuraCore = 0.05f;
// 足す光の上限（内の光がいくら強くても、縁が白く飛ばない）。
static const float kAuraAddMax = 0.55f;
// 沈んだ画に残る色を、閃きの色へ寄せる割合。
static const float kHushTint = 0.4f;

// 明るさ（Rec.709 の重み）。
float Luma(float3 color)
{
    return color.r * 0.2126f + color.g * 0.7152f + color.b * 0.0722f;
}

// なめらかな値のノイズ（0〜1）。
float ValueNoise(float2 p)
{
    const float2 cell = floor(p);
    const float2 f = frac(p);
    const float2 w = f * f * (3.0f - 2.0f * f);
    const float a = HikariHash12(cell);
    const float b = HikariHash12(cell + float2(1.0f, 0.0f));
    const float c = HikariHash12(cell + float2(0.0f, 1.0f));
    const float d = HikariHash12(cell + float2(1.0f, 1.0f));
    return lerp(lerp(a, b, w.x), lerp(c, d, w.x), w.y);
}

// 半径 radius の所を山にした帯（0〜1）。
float Band(float dist, float radius, float width)
{
    const float x = (dist - radius) / max(width, 1.0e-3f);
    return exp(-x * x);
}

// ひょうたんの画素か（面の分類：不透明の、いちばん手前の面。手が前にある所は入らない）。
float GourdMask(float2 uv)
{
    return HikariPostHasGroup(uv, kGourdGroup) ? 1.0f : 0.0f;
}

float4 main(HikariPostEffectInput input) : SV_TARGET
{
    const float4 scene = gSceneTex.SampleLevel(gLinearClamp, input.uv, 0.0f);
    const float pull = max(gUser[8].x, 0.0f);
    const float haze = max(gUser[8].y, 0.0f);
    const float ring = gUser[9].y;
    const float flash = max(gUser[9].z, 0.0f);
    const float flow = saturate(gUser[9].w);
    const float hit = max(gUser[10].w, 0.0f);
    const float aura = max(gUser[7].x, 0.0f);
    const float punch = saturate(gUser[4].x);
    const float hitFlash = max(gUser[4].w, 0.0f);
    const float hitFrame = saturate(gUser[0].x);
    const float hitFlow = saturate(gUser[0].y);
    const float hitChroma = max(gUser[0].z, 0.0f);
    const float hitZoom = clamp(gUser[0].w, 0.0f, 0.5f);
    const float hush = saturate(gUser[3].x);
    if (pull <= 0.0f && haze <= 0.0f && abs(ring) <= 0.0f && flash <= 0.0f && flow <= 0.0f && hit <= 0.0f &&
        aura <= 0.0f && punch <= 0.0f && hitFlash <= 0.0f && hitFrame <= 0.0f && hitFlow <= 0.0f && hitZoom <= 0.0f && hush <= 0.0f)
        return scene;

    // 口からの向きと距離は、画面の高さを 1 とした正方形の座標で測る（輪と寄りを、横長の画面でも円にする）。
    const float2 resolution = max(float2(gResolutionX, gResolutionY), 1.0f.xx);
    const float2 aspect = float2(resolution.x / resolution.y, 1.0f);
    const float2 mouth = gUser[8].zw;
    const float2 offset = (input.uv - mouth) * aspect;
    const float dist = length(offset);
    const float2 outward = dist > 1.0e-4f ? offset / dist : 0.0f.xx;
    const float2 toBorder = min(input.uv, 1.0f - input.uv);
    const float inside = saturate(min(toBorder.x, toBorder.y) / kBorderFade);

    // 寄りの形：芯の内は 0 → 山で 1 → 外の半径で 0。
    const float core = max(gUser[11].y, 0.0f);
    const float peak = max(gUser[11].z, core + 1.0e-3f);
    const float outer = max(gUser[11].w, peak + 1.0e-3f);
    const float lens = smoothstep(core, peak, dist) * (1.0f - smoothstep(peak, outer, dist));

    // 口の輪：芯の内へ入った分は消す（口のまわりを引き伸ばさない）。
    const float width = max(gUser[12].y, 1.0e-3f);
    const float wave = Band(dist, max(gUser[9].x, 0.0f), width) * smoothstep(core, core + width, dist);
    // 命中の輪。
    const float2 offsetHit = (input.uv - gUser[10].xy) * aspect;
    const float distHit = length(offsetHit);
    const float2 outwardHit = distHit > 1.0e-4f ? offsetHit / distHit : 0.0f.xx;
    const float waveHit = hit * Band(distHit, max(gUser[10].z, 0.0f), max(gUser[2].z, 1.0e-3f));

    // ずらし：寄りとすぼまる輪は、外の画を取って来る（画が口へ寄る）。広がる輪は、内の画を取って来る（画が外へ押される）。
    const float warpAmount = max(gUser[12].x, 0.0f);
    float2 warp = outward / aspect * ((max(gUser[11].x, 0.0f) * pull * lens - warpAmount * ring * wave) * inside);
    warp -= outwardHit / aspect * (max(gUser[2].w, 0.0f) * waveHit * inside);
    // 命中の寄り：画ぜんたいが、当たった所へ一瞬寄る（近いほど小さく、縁は引き伸ばさない）。
    warp -= (input.uv - gUser[10].xy) * (hitZoom * inside);

    // 陽炎：口の少し上を中心に、上へ伸びた楕円の内で、昇って行くノイズの分だけ画をずらす。
    [branch]
    if (haze > 0.0f)
    {
        const float radius = max(gUser[12].w, 1.0e-3f);
        const float stretch = max(gUser[13].w, 1.0f);
        // 画面は下が +v。上（−v）へ伸ばす。
        const float2 h = float2(offset.x, offset.y + radius * 0.5f * (stretch - 1.0f)) / float2(radius, radius * stretch);
        const float mask = saturate(1.0f - dot(h, h));
        [branch]
        if (mask > 0.0f)
        {
            const float2 p = offset * max(gUser[13].y, 0.0f) + float2(0.0f, gTime * gUser[13].z);
            const float2 coarse = float2(ValueNoise(p), ValueNoise(p + 37.3f)) - 0.5f;
            const float2 fine = float2(ValueNoise(p * 2.3f + 11.7f), ValueNoise(p * 2.3f + 53.1f)) - 0.5f;
            warp += (coarse + 0.5f * fine) * (max(gUser[13].x, 0.0f) * min(haze, 3.0f) * mask * mask * inside) / aspect;
        }
    }
    const float2 warpedUv = input.uv + warp;

    // 色ずれ：赤をさらに外、青を内から取る（寄りと輪の所だけ）。
    const float shiftPixels = max(gUser[12].z, 0.0f) * (saturate(pull) * lens + abs(ring) * wave + waveHit) * inside;
    const float2 split = outward / aspect * (shiftPixels / kReferenceHeight) +
                         outwardHit / aspect * (hitChroma * saturate(distHit * 1.6f) * inside / kReferenceHeight);
    float3 color;
    const float sharp = max(gUser[15].w, 0.0f);
    const float streak = flow * smoothstep(sharp, sharp + 0.35f, dist);
    // 命中の流れ：当たった所から外へ。口の流れと重なる時は、強い方だけを掛ける。
    const float hitSharp = max(gUser[2].y, 0.0f);
    const float hitStreak = hitFlow * smoothstep(hitSharp, hitSharp + 0.4f, distHit);
    [branch]
    if (streak > 0.0f || hitStreak > 0.0f)
    {
        // 流れ：画素から中心（口か、当たった所）へ向けて並べて平均する（外へ流れて見える）。並びの長さは、中心までの距離 ×
        // 割合 × 強さ。
        const float2 toMouth = (mouth - warpedUv) * (max(gUser[15].z, 0.0f) * streak);
        const float2 toHit = (gUser[10].xy - warpedUv) * (max(gUser[2].x, 0.0f) * hitStreak);
        const float2 stepUv = (hitStreak > streak ? toHit : toMouth) / float(kBlurTaps);
        const float jitter = HikariInterleavedGradientNoise(input.position.xy, 0u);
        float3 sum = 0.0f.xxx;
        [unroll]
        for (int i = 0; i < kBlurTaps; ++i)
        {
            const float2 uv = warpedUv + stepUv * (float(i) + jitter);
            sum += float3(gSceneTex.SampleLevel(gLinearClamp, uv + split, 0.0f).r,
                          gSceneTex.SampleLevel(gLinearClamp, uv, 0.0f).g,
                          gSceneTex.SampleLevel(gLinearClamp, uv - split, 0.0f).b);
        }
        color = sum / float(kBlurTaps);
    }
    else
    {
        color.r = gSceneTex.SampleLevel(gLinearClamp, warpedUv + split, 0.0f).r;
        color.g = gSceneTex.SampleLevel(gLinearClamp, warpedUv, 0.0f).g;
        color.b = gSceneTex.SampleLevel(gLinearClamp, warpedUv - split, 0.0f).b;
    }
    color = max(color, 0.0f);

    // 命中の押しと閃き：当たった所から離れた画を暗く沈め、当たった所のまわりの画を、閃きの色で明るくする（掛け算）。
    [branch]
    if (punch > 0.0f || hitFlash > 0.0f)
    {
        const float reach = max(gUser[4].y, 1.0e-3f);
        const float near = exp(-distHit * distHit / (reach * reach));
        color *= 1.0f - saturate(gUser[4].z) * punch * (1.0f - near);
        color *= 1.0f + hitFlash * near * max(gUser[14].xyz, 0.0f);
    }

    // 沈み：口のまわりを残して、離れた画ほど暗く、色を落とす（掛け算。灯に照らされた所は、近いので残る）。
    [branch]
    if (hush > 0.0f)
    {
        const float keep = max(gUser[3].y, 1.0e-3f);
        const float away = hush * (1.0f - exp(-dist * dist / (keep * keep)));
        // 残る色は、閃きの色（ふだんは青緑）へ少し寄せる。
        color = lerp(color, Luma(color) * lerp(1.0f.xxx, saturate(gUser[14].xyz), kHushTint), saturate(gUser[3].w) * away);
        color *= 1.0f - saturate(gUser[3].z) * away;
    }

    // 内の光：ひょうたんの画素だけが、内から灯る。ずらした後の画に合わせて、分類もずらした所で読む。
    [branch]
    if (aura > 0.0f)
    {
        const float gourdRadius = max(gUser[7].w, 1.0e-3f);
        const float2 local = (warpedUv - gUser[7].yz) * aspect / gourdRadius;
        [branch]
        if (dot(local, local) < kAuraReach * kAuraReach)
        {
            // 分類の画は描画の解像度で、縁が画素の単位で揺れる：まわりの 4 点と均して、縁をなだらかにする。
            const float2 texel = 1.0f / resolution;
            float cover = 2.0f * GourdMask(warpedUv);
            cover += GourdMask(warpedUv + float2(texel.x, 0.0f)) + GourdMask(warpedUv - float2(texel.x, 0.0f));
            cover += GourdMask(warpedUv + float2(0.0f, texel.y)) + GourdMask(warpedUv - float2(0.0f, texel.y));
            cover /= 6.0f;
            [branch]
            if (cover > 0.0f)
            {
                // 縁からの深さ：まわりの点のうち、ひょうたんの内にある割合（輪郭の上で半分、内で 1）。
                float deep = 0.0f;
                const float spin = HikariInterleavedGradientNoise(input.position.xy, 0u);
                [unroll]
                for (int k = 0; k < kAuraTaps; ++k)
                {
                    // 点は、画素ごとに回した渦巻きに並べる（決まった輪に並べると、近くで見た時に、多角形の筋が浮き出る）。
                    const float angle = 2.3999632f * float(k) + 6.2831853f * spin;
                    const float reach = kAuraEdgeReach * sqrt((float(k) + 0.5f) / float(kAuraTaps)) * 1.35f;
                    deep += GourdMask(warpedUv + float2(cos(angle), sin(angle)) * (reach * gourdRadius) / aspect);
                }
                deep /= float(kAuraTaps);
                // まだら：ゆっくり昇る、なめらかな濃淡（線や点にしない）。
                const float rise = gTime * gUser[6].z;
                const float2 p = local * max(gUser[6].y, 0.0f) + float2(0.0f, rise);
                const float n = 0.62f * ValueNoise(p) + 0.38f * ValueNoise(p * 2.3f + float2(19.1f, rise * 0.7f));
                const float mottle = smoothstep(0.2f, 0.8f, n);
                // ゆらぎ：内の火が揺れるように、全体の明るさが上下する。
                const float flicker = 1.0f - saturate(gUser[6].w) * ValueNoise(float2(gTime * 6.0f, 3.7f));
                const float rimLight = 1.0f + max(gUser[5].w, 0.0f) * (1.0f - smoothstep(0.5f, 1.0f, deep));
                // 殻の陰影を残す（暗い所は暗く。上から塗った光に見せない）。
                const float white = max(gDisplayToScene, 1.0e-6f);
                const float shade = lerp(1.0f, saturate(Luma(color) / (0.5f * white)), kAuraShade);
                const float3 tint = pow(saturate(gUser[5].xyz), max(gDisplayGamma, 0.01f)) * white;
                // 殻の色と陰影を残して、内から染める（上から白く塗った光に見せない）：画素の明るさを光の色へ寄せて持ち上げ、
                // 足す光は縁（輪郭の内側）に寄せる。真ん中は、殻の模様が見えたまま色が乗る。
                const float body = max(gUser[6].x, 0.0f) * aura * cover * (0.3f + 0.7f * mottle) * flicker;
                const float3 hue = tint / max(Luma(tint), 1.0e-6f);
                const float dye = min(saturate(kAuraDye * body), kAuraDyeMax);
                color = lerp(color, hue * (Luma(color) * kAuraDyeLift + kAuraDyeFloor * white), dye);
                const float rim = 1.0f - smoothstep(0.45f, 0.95f, deep);
                color += tint * (min(body, kAuraAddMax) * (kAuraCore + (rimLight - kAuraCore) * rim) * shade);
            }
        }
    }

    // 閃き：口に近いほど強く、画を明るくして色を寄せる（掛け算）。
    [branch]
    if (flash > 0.0f)
    {
        const float reach = max(gUser[14].w, 1.0e-3f);
        const float glow = flash * exp(-dist * dist / (reach * reach));
        color *= 1.0f + max(gUser[15].x, 0.0f) * glow * max(gUser[14].xyz, 0.0f);
    }

    // 画面の縁（画面の中心から測る）：寄っている間、少し暗くし、色を少し落とす。
    const float edge = saturate(length((input.uv - 0.5f) * aspect) / (0.5f * length(aspect)));
    const float rim = saturate(pull) * saturate(gUser[15].y) * smoothstep(kRimStart, 1.0f, edge);
    color = lerp(color, Luma(color).xxx, kRimDesaturate * rim) * (1.0f - rim);

    // 命中の一枚：明るさで 2 つに割る（白は閃きの色へ寄せる。吸った火の弾なら炎の色になる）。
    [branch]
    if (hitFrame > 0.0f)
    {
        const float pivot = max(gUser[1].x, 1.0e-4f);
        const float level = saturate(0.5f + (log2(max(Luma(color), 1.0e-5f)) - log2(pivot)) * max(gUser[1].y, 0.0f));
        const float3 light = gUser[1].z * lerp(1.0f.xxx, saturate(gUser[14].xyz), 0.6f);
        color = lerp(color, lerp(gUser[1].w.xxx, light, level), hitFrame);
    }
    return float4(color, scene.a);
}
