// 締めの演出の飛ぶ区間の「追い撮りのぶれ」（Action Post。露出済みのシーン線形 HDR のまま返す。ブルームの前）。
// エンジンの動きのぼかしは、骨のある模型（プレイヤー）の画素を「世界に止まっている物」として流すので、カメラと一緒に飛ぶ
// プレイヤーまで背景と同じにぶれる。ここでは、この画素の点が前のフレームのカメラのどこに写っていたかを求めて流れを出し、
// プレイヤーの画素（分類の印）は流さず、背景のぼかしにも混ぜない。
// 行動の後処理は画面の深さを読めない（エンジンが断る）ので、奥行きは決めた形から出す：カメラの下の雲海の面（水平の面）と、
// カメラを囲む空気の球（半径 m）の、近い方。雲海はすぐ下を速く流れ、空は進む向きから放射に流れる。
#include "HIKARI/PostEffect.hlsli"

Texture2D<float4> gSceneTex : register(t0);
// s0 は必ず使う（使わないとコンパイラが外し、ポスト効果の契約「b0・t0・s0 が要る」を満たさず、効果が断られる）。
SamplerState gLinearClamp : register(s0);

// gUser の置き場所（ChaseBlur.hposteffect の params と同じ。0〜5 はコードが毎フレーム送る）：
// 0: x 流れの倍率（シャッターの割合 × 基準のフレームの長さ / このフレームの長さ × 区間の強さ。0 で何もしない）、
//    y 長さの上限（1080p の画素）、z 流さない分類の印（ビット。float で送る）、w 有効 (0/1)
// 1〜3: 今のカメラの視線の向き (ndc.x, ndc.y, 1) を、前のカメラの座標（右・上・前、前で割ると前の NDC）へ写す 3 行。
//    w はカメラの動き（前のカメラの座標、同じ割り方）。点 = 視線の向き × 奥行き + 動き。
// 4: x 近い面、y 遠い面 (m)、z・w 守る楕円の中心 UV（雲と体のまわり。流れを弱める）
// 5: x 守る楕円の半径（画面の高さを 1）、y 縁のぼかし（半径に対する割合）、z 楕円の内で流れを弱める割合 (0〜1)
// 6: x 取り出しの数（4〜24）、z カメラから雲海の面までの高さ (m。0 で面を使わない)、w 空気の球の半径 (m。0 で向きの変化だけ)
// 7: 今のカメラの視線の向き (ndc.x, ndc.y, 1) の、世界の上向きの成分を出す行

static const int kMaxTaps = 24;

float2 PreviousUv(float2 uv, out bool valid)
{
    const float2 ndc = float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);
    const float3 ray = float3(ndc, 1.0f);
    const float3 dir = float3(dot(gUser[1].xyz, ray), dot(gUser[2].xyz, ray), dot(gUser[3].xyz, ray));
    // 奥行き（視線の前向きの長さ）：下を向いた視線は雲海の面まで、ほかは空気の球まで。どちらも無ければ無限遠（向きの変化だけ）。
    const float rise = dot(gUser[7].xyz, ray);
    float viewZ = 0.0f;
    if (gUser[6].w > 0.0f)
        viewZ = gUser[6].w / max(length(ray), 1.0e-3f);
    if (gUser[6].z > 0.0f && rise < -1.0e-3f)
    {
        const float deck = gUser[6].z / -rise;
        viewZ = viewZ > 0.0f ? min(viewZ, deck) : deck;
    }
    float3 q = dir;
    if (viewZ > 0.0f)
        q = dir * viewZ + float3(gUser[1].w, gUser[2].w, gUser[3].w);
    valid = q.z > 1.0e-3f;
    const float2 previousNdc = q.xy / max(q.z, 1.0e-3f);
    return float2(previousNdc.x * 0.5f + 0.5f, 0.5f - previousNdc.y * 0.5f);
}

// 守る楕円の内の度合い（内 1、縁のぼかしを越えて 0）。
float InsideGuard(float2 uv, float aspect)
{
    const float radius = gUser[5].x;
    if (radius <= 0.0f)
        return 0.0f;
    const float feather = max(gUser[5].y, 1.0e-3f) * radius;
    return 1.0f - smoothstep(radius, radius + feather, length((uv - gUser[4].zw) * float2(aspect, 1.0f)));
}

float4 main(HikariPostEffectInput input) : SV_TARGET
{
    const float4 scene = gSceneTex.SampleLevel(gLinearClamp, input.uv, 0.0f);
    const float scale = gUser[0].x;
    if (gUser[0].w < 0.5f || scale <= 0.0f)
        return scene;
    const uint keep = (uint)(gUser[0].z + 0.5f);
    if (keep != 0u && HikariPostHasGroup(input.uv, keep))
        return scene;

    const float2 resolution = max(float2(gResolutionX, gResolutionY), 1.0f.xx);
    const float aspect = resolution.x / resolution.y;
    bool valid;
    const float2 previous = PreviousUv(input.uv, valid);
    if (!valid)
        return scene;
    // 流れ（画素）：前のフレームの位置から今の位置へ。長さは上限で切る（1080p の画素を、この画面の高さへ直す）。
    float2 flow = (input.uv - previous) * resolution * scale;
    flow *= 1.0f - saturate(gUser[5].z) * InsideGuard(input.uv, aspect);
    const float limit = max(gUser[0].y, 0.0f) * resolution.y / 1080.0f;
    const float flowLength = sqrt(dot(flow, flow));
    if (flowLength > limit)
        flow *= limit / max(flowLength, 1.0e-4f);
    if (dot(flow, flow) < 0.25f)
        return scene;

    // 流れに沿って前後へ等間隔に取り出して平均する（画素ごとに決まった揺らぎで段を目立たなくする）。分類の印の付いた画素
    // （プレイヤー）は数えない：背景のぼかしに体の色を引きずらない。
    const int taps = clamp((int)gUser[6].x, 4, kMaxTaps);
    const float jitter = HikariInterleavedGradientNoise(input.position.xy, 0u) - 0.5f;
    float3 sum = scene.rgb;
    float weight = 1.0f;
    [loop]
    for (int i = 0; i < taps; ++i)
    {
        const float t = ((float)i + 0.5f + jitter) / (float)taps - 0.5f;
        const float2 uv = input.uv + flow * t / resolution;
        if (keep != 0u && HikariPostHasGroup(uv, keep))
            continue;
        sum += gSceneTex.SampleLevel(gLinearClamp, uv, 0.0f).rgb;
        weight += 1.0f;
    }
    return float4(max(sum / weight, 0.0f), scene.a);
}
