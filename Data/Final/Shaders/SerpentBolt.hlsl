// 第三段階の大蛇の雷。折れ線の点を並べて渡し、隣り合う 2 点の間を、カメラへ向いた帯で描く（光を足すだけ。
// 深度へは書かない）。帯の中心が白く焼けた芯、そのまわりが色のついた光のにじみ。
// インスタンス i が「点 i から点 i+1 まで」の帯。点の「次がある」が 0 の所で折れ線が切れる（その点からは描かない）。
// 帯の端の向きは前後の点から決めるので、折れ目で帯が切れたり重なったりしない。
#include "HIKARI/Lighting.hlsli"
#include "HIKARI/ShaderLib.hlsli"

struct SerpentBoltPoint
{
    // xyz 位置、w 芯の半分の幅 (m)。負の値は「芯の無い淡い帯」（絶対値が、帯の半分の幅）
    float4 place;
    // rgb 光の色 × 強さ（画面の白を 1 とした明るさ）、a 次の点がある（1）・ここで切れる（0）
    float4 light;
};

StructuredBuffer<SerpentBoltPoint> gSerpentBoltPoints : HIKARI_SURFACE_INSTANCES;

HIKARI_SURFACE_CONSTANTS_BEGIN
    float4 gSerpentBoltShape;  // x にじみの幅（芯の幅の何倍か）、y 芯の白さ、z にじみの強さ、w 霧の掛かり方（0〜1）
HIKARI_SURFACE_CONSTANTS_END

struct SerpentBoltVertex
{
    float4 position : SV_POSITION;
    float3 worldPosition : TEXCOORD0;
    float3 light : TEXCOORD1;
    // 帯の横の位置（−1〜1。0 が中心）。
    float across : TEXCOORD2;
    // 1 なら、芯の無い淡い帯。
    float soft : TEXCOORD3;
};

SerpentBoltVertex SurfaceVS(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    SerpentBoltVertex output;
    output.position = float4(0.0f, 0.0f, 0.0f, 1.0f);
    output.worldPosition = 0.0f.xxx;
    output.light = 0.0f.xxx;
    output.across = 0.0f;
    output.soft = 0.0f;
    const SerpentBoltPoint from = gSerpentBoltPoints[instanceId];
    if (from.light.a < 0.5f)
    {
        return output;
    }
    const SerpentBoltPoint to = gSerpentBoltPoints[instanceId + 1u];
    const float3 along = to.place.xyz - from.place.xyz;
    // 前と次の点（無ければ、この区間をそのまま延ばす）。
    float3 before = from.place.xyz - along;
    if (instanceId > 0u)
    {
        const SerpentBoltPoint previous = gSerpentBoltPoints[instanceId - 1u];
        if (previous.light.a > 0.5f)
        {
            before = previous.place.xyz;
        }
    }
    float3 after = to.place.xyz + along;
    if (to.light.a > 0.5f)
    {
        after = gSerpentBoltPoints[instanceId + 2u].place.xyz;
    }
    const bool far = vertexId >= 2u;
    const float side = (vertexId & 1u) != 0u ? 1.0f : -1.0f;
    const float3 place = far ? to.place.xyz : from.place.xyz;
    const float signedWidth = far ? to.place.w : from.place.w;
    const float width = abs(signedWidth);
    const bool soft = from.place.w < 0.0f;
    const float3 flow = far ? after - from.place.xyz : to.place.xyz - before;
    const float3 toCamera = HikariViewCameraPosition() - place;
    const float3 sideways = cross(flow, toCamera);
    const float length2 = dot(sideways, sideways);
    const float3 offset = length2 > 1.0e-10f ? sideways * rsqrt(length2) : float3(1.0f, 0.0f, 0.0f);
    // カメラのすぐ前を通る所は帯を細くする（近いほど画面を覆ってしまうため）。
    const float nearScale = lerp(0.35f, 1.0f, saturate(length(toCamera) / 30.0f));
    // 淡い帯は、決めた幅のまま描く（当たる幅を見せる帯なので、近くでも細くしない）。
    const float reach = soft ? width : width * nearScale * max(gSerpentBoltShape.x, 1.0f);
    output.worldPosition = place + offset * (side * reach);
    output.soft = soft ? 1.0f : 0.0f;
    output.light = far ? to.light.rgb : from.light.rgb;
    output.across = side;
    output.position = mul(HikariSurfaceViewProjection, float4(output.worldPosition, 1.0f));
    return output;
}

float4 SurfaceDepthAwarePS(SerpentBoltVertex input) : SV_TARGET
{
    if (input.soft > 0.5f)
    {
        // 芯の無い淡い帯：中心が少し濃く、縁へなめらかに消える。
        const float t = saturate(1.0f - abs(input.across));
        float3 band = input.light * (t * t * (3.0f - 2.0f * t)) * (0.55f + 0.45f * t);
        band *= 1.0f - HikariFogAmount(input.worldPosition) * gSerpentBoltShape.w;
        if (dot(band, 1.0f.xxx) <= 1.0e-4f)
        {
            discard;
        }
        return float4(band, 0.0f);
    }
    const float spread = max(gSerpentBoltShape.x, 1.0f);
    // 芯の幅を 1 とした、中心からの距離。
    const float offset = abs(input.across) * spread;
    const float core = exp(-offset * offset * 1.4f);
    // にじみは帯の縁で 0 になるように引く。
    const float falloff = 1.0f / (1.0f + offset * offset * 0.9f);
    const float edge = 1.0f / (1.0f + spread * spread * 0.9f);
    const float glow = max(falloff * sqrt(falloff) - edge * sqrt(edge), 0.0f);
    const float brightness = dot(input.light, float3(0.2126f, 0.7152f, 0.0722f));
    float3 color = input.light * (core + glow * gSerpentBoltShape.z) + brightness * core * core * gSerpentBoltShape.y;
    color *= 1.0f - HikariFogAmount(input.worldPosition) * gSerpentBoltShape.w;
    if (dot(color, 1.0f.xxx) <= 1.0e-4f)
    {
        discard;
    }
    // 明るさは画面の白を 1 として決める。公開のシェーダー層に、その明るさを出力へ写す関数が無いので、出力へそのまま
    // 書く（出力に掛かっている露出は、表示の露出とほぼ同じ）。足すだけなので不透明度は 0。
    return float4(color, 0.0f);
}
